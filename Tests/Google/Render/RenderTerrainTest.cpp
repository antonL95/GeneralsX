#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"
#include "W3DDevice/GameClient/W3DLayerRenderCache.h"
#include "W3DDevice/GameClient/W3DLayerTerrainDraw.h"

#include "RenderDevice.h"
#include "RenderEffectLayouts.h"
#include "RenderHeldArrays.h"
#include "RenderTextureConvert.h"
#include "RenderTextureDesc.h"
#include "retailfx.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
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

TEST(RenderTerrain, SharedCacheReusesShadersAndLayoutsAndKeepsPipelineStateDistinct)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	if (!device->Caps().shaderPipelines)
		GTEST_SKIP() << "shader pipelines unavailable";

	W3DLayerRenderCache cache(*device);
	const auto vertex = cache.Fixed_Vertex({}, error);
	const auto pixel = cache.Fixed_Pixel({}, error);
	ASSERT_TRUE(vertex && pixel) << error;
	EXPECT_EQ(cache.Fixed_Vertex({}, error).id.value, vertex.id.value);
	EXPECT_EQ(cache.Fixed_Pixel({}, error).layout, pixel.layout);

	constexpr std::uint32_t positionFvf = 0x002;
	const auto layout = cache.Fvf_Layout(positionFvf);
	ASSERT_TRUE(layout);
	VertexLayoutDesc desc;
	ASSERT_TRUE(Layout_From_Fvf(positionFvf, desc));
	EXPECT_EQ(cache.Layout(desc).value, layout.value);

	PipelineDesc pipeline;
	pipeline.vertexShader = vertex.id;
	pipeline.pixelShader = pixel.id;
	pipeline.vertexLayout = layout;
	pipeline.targets.color[0] = PixelFormat::BGRA8;
	pipeline.targets.colorCount = 1;
	pipeline.depthStencil.depthTest = false;
	pipeline.depthStencil.depthWrite = false;
	pipeline.label = "shared cache first draw";
	const auto original = cache.Pipeline(pipeline, &error);
	ASSERT_TRUE(original) << error;
	pipeline.label = "shared cache second draw";
	EXPECT_EQ(cache.Pipeline(pipeline, &error).value, original.value);
	pipeline.blend[0].writeMask = ColorWriteRed;
	const auto masked = cache.Pipeline(pipeline, &error);
	ASSERT_TRUE(masked) << error;
	EXPECT_NE(masked.value, original.value);
}

std::uint16_t Pack_A1R5G5B5(std::uint8_t r8, std::uint8_t g8, std::uint8_t b8, bool opaque)
{
	const std::uint16_t a = opaque ? 0x8000u : 0x0000u;
	return static_cast<std::uint16_t>(a | ((r8 >> 3) << 10) | ((g8 >> 3) << 5) | (b8 >> 3));
}

std::vector<std::uint8_t> Read_Texture_Sync(Device &device, TextureId texture, std::uint32_t width,
	std::uint32_t height, std::uint32_t rowBytes, std::uint32_t level = 0)
{
	TextureRegion region;
	region.level = level;
	region.width = width;
	region.height = height;
	std::vector<std::uint8_t> pixels(static_cast<std::size_t>(rowBytes) * height);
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

TextureId Make_Color_Target(Device &device, std::uint32_t width, std::uint32_t height, const char *label)
{
	TextureDesc desc;
	desc.format = PixelFormat::BGRA8;
	desc.width = width;
	desc.height = height;
	desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource | TextureUsage::Sampled;
	desc.label = label;
	return device.Create_Texture(desc);
}

std::vector<std::uint16_t> Build_Bordered_Terrain_Atlas()
{
	constexpr std::uint32_t width = 32;
	constexpr std::uint32_t height = 32;
	std::vector<std::uint16_t> pixels(width * height, Pack_A1R5G5B5(0, 0, 0, true));

	for (std::uint32_t y = 4; y < 12; ++y)
		for (std::uint32_t x = 4; x < 12; ++x)
		{
			const std::uint8_t r = static_cast<std::uint8_t>(40 + (x - 4) * 28);
			const std::uint8_t g = static_cast<std::uint8_t>(200 - (y - 4) * 20);
			const std::uint8_t b = 48;
			pixels[y * width + x] = Pack_A1R5G5B5(r, g, b, true);
		}

	for (std::uint32_t y = 4; y < 12; ++y)
	{
		std::memcpy(&pixels[y * width + 0], &pixels[y * width + 8], 4 * sizeof(std::uint16_t));
		std::memcpy(&pixels[y * width + 12], &pixels[y * width + 4], 4 * sizeof(std::uint16_t));
	}
	for (std::uint32_t j = 0; j < 4; ++j)
	{
		std::memcpy(&pixels[j * width + 0], &pixels[(j + 8) * width + 0], 16 * sizeof(std::uint16_t));
		std::memcpy(&pixels[(12 + j) * width + 0], &pixels[(4 + j) * width + 0], 16 * sizeof(std::uint16_t));
	}

	for (std::uint32_t y = 0; y < 16; ++y)
		for (std::uint32_t x = 16; x < 32; ++x)
			pixels[y * width + x] = Pack_A1R5G5B5(48, 128, 224, true);

	for (std::uint32_t y = 16; y < 32; ++y)
		for (std::uint32_t x = 0; x < 16; ++x)
			pixels[y * width + x] = Pack_A1R5G5B5(240, 160, 80, false);

	for (std::uint32_t y = 16; y < 32; ++y)
		for (std::uint32_t x = 16; x < 32; ++x)
			pixels[y * width + x] = Pack_A1R5G5B5(216, 200, 144, true);

	return pixels;
}

std::vector<std::uint8_t> Render_Atlas_Region(Device &device, W3DLayerTerrainDraw &drawer, TextureId target,
	std::uint32_t targetSize, TextureId atlas, const SamplerDesc &sampler, float minU, float minV, float maxU, float maxV)
{
	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	const Viewport viewport{0.0f, 0.0f, static_cast<float>(targetSize), static_cast<float>(targetSize), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, targetSize, targetSize};

	device.Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.color[0].clearColor[0] = 0.0f;
	pass.color[0].clearColor[1] = 0.0f;
	pass.color[0].clearColor[2] = 0.0f;
	pass.color[0].clearColor[3] = 0.0f;
	pass.label = "terrain atlas look check";
	device.Begin_Pass(pass);
	drawer.Begin(formats, viewport, scissor);
	std::string error;
	EXPECT_TRUE(drawer.Draw_Atlas_Sample(atlas, sampler, minU, minV, maxU, maxV, &error)) << error;
	drawer.End();
	device.End_Pass();
	device.End_Frame();
	return Read_Texture_Sync(device, target, targetSize, targetSize, targetSize * 4u);
}

TEST(RenderTerrain, AtlasPacked16MultiMipMatchesReference)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	ASSERT_TRUE(device->Caps().packed16);

	const std::vector<std::uint16_t> level0 = Build_Bordered_Terrain_Atlas();
	std::vector<std::uint16_t> expectedMip1(16 * 16);
	std::vector<std::uint16_t> expectedMip2(8 * 8);
	Box_Filter_A1R5G5B5_Mip(level0.data(), 32, 32, expectedMip1.data());
	Box_Filter_A1R5G5B5_Mip(expectedMip1.data(), 16, 16, expectedMip2.data());

	const W3DLayerTerrainAtlas packed = Create_Terrain_Atlas(*device, 32, 32, 3, level0.data(), true, &error);
	ASSERT_TRUE(packed.texture) << error;
	EXPECT_EQ(packed.format, PixelFormat::BGR5A1);
	EXPECT_EQ(packed.levels, 3u);
	EXPECT_EQ(packed.totalBytes, (32u * 32u + 16u * 16u + 8u * 8u) * 2u);

	const W3DLayerTerrainAtlas expanded = Create_Terrain_Atlas(*device, 32, 32, 3, level0.data(), false, &error);
	ASSERT_TRUE(expanded.texture) << error;
	EXPECT_EQ(expanded.format, PixelFormat::BGRA8);
	EXPECT_EQ(expanded.levels, 3u);
	EXPECT_EQ(expanded.totalBytes, (32u * 32u + 16u * 16u + 8u * 8u) * 4u);

	const auto readMip0 = Read_Texture_Sync(*device, packed.texture, 32, 32, 32 * 2, 0);
	const auto readMip1 = Read_Texture_Sync(*device, packed.texture, 16, 16, 16 * 2, 1);
	const auto readMip2 = Read_Texture_Sync(*device, packed.texture, 8, 8, 8 * 2, 2);
	ASSERT_EQ(readMip0.size(), level0.size() * 2);
	ASSERT_EQ(readMip1.size(), expectedMip1.size() * 2);
	ASSERT_EQ(readMip2.size(), expectedMip2.size() * 2);
	EXPECT_EQ(0, std::memcmp(readMip0.data(), level0.data(), readMip0.size()));
	EXPECT_EQ(0, std::memcmp(readMip1.data(), expectedMip1.data(), readMip1.size()));
	EXPECT_EQ(0, std::memcmp(readMip2.data(), expectedMip2.data(), readMip2.size()));

	const TextureId packedTarget = Make_Color_Target(*device, 16, 16, "packed atlas target");
	const TextureId expandedTarget = Make_Color_Target(*device, 16, 16, "expanded atlas target");
	ASSERT_TRUE(packedTarget);
	ASSERT_TRUE(expandedTarget);
	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);

	auto checkMip = [&](std::uint32_t mip, Filter filter, float minU, float minV, float maxU, float maxV) {
		SamplerDesc sampler;
		sampler.addressU = AddressMode::Clamp;
		sampler.addressV = AddressMode::Clamp;
		sampler.minFilter = filter;
		sampler.magFilter = filter;
		sampler.mipFilter = MipFilter::Nearest;
		sampler.minLod = static_cast<float>(mip);
		sampler.maxLod = static_cast<float>(mip);
		const auto actual = Render_Atlas_Region(*device, drawer, packedTarget, 16, packed.texture, sampler, minU, minV, maxU, maxV);
		const auto reference = Render_Atlas_Region(*device, drawer, expandedTarget, 16, expanded.texture, sampler, minU, minV, maxU, maxV);
		EXPECT_EQ(actual.size(), 16u * 16u * 4u);
		EXPECT_EQ(reference.size(), 16u * 16u * 4u);
		if (actual.size() != reference.size())
			return actual;
		for (std::size_t i = 0; i < actual.size(); ++i)
			EXPECT_NEAR(actual[i], reference[i], 2) << "mip=" << mip << " byte=" << i;
		return actual;
	};

	const auto mip0Tile0 = checkMip(0, Filter::Linear, 4.0f / 32.0f, 4.0f / 32.0f, 12.0f / 32.0f, 12.0f / 32.0f);
	EXPECT_GT(mip0Tile0[(0 * 16 + 14) * 4 + 2], mip0Tile0[(0 * 16 + 1) * 4 + 2] + 120);
	EXPECT_EQ(mip0Tile0[(8 * 16 + 8) * 4 + 3], 255u);

	const auto mip1Full = checkMip(1, Filter::Linear, 0.0f, 0.0f, 1.0f, 1.0f);
	EXPECT_GT(mip1Full[(2 * 16 + 12) * 4 + 0], 200u);
	EXPECT_EQ(mip1Full[(2 * 16 + 12) * 4 + 3], 255u);
	EXPECT_EQ(mip1Full[(12 * 16 + 4) * 4 + 3], 0u);
	EXPECT_GT(mip1Full[(12 * 16 + 4) * 4 + 2], 200u);

	const auto mip2Full = checkMip(2, Filter::Nearest, 0.0f, 0.0f, 1.0f, 1.0f);
	EXPECT_GT(mip2Full[(12 * 16 + 12) * 4 + 2], 180u);
	EXPECT_EQ(mip2Full[(12 * 16 + 12) * 4 + 3], 255u);
	EXPECT_EQ(mip2Full[(12 * 16 + 4) * 4 + 3], 0u);

	EXPECT_EQ(drawer.Counts().atlasSampleDraws, 6u);

	device->Release_Texture(packedTarget);
	device->Release_Texture(expandedTarget);
	device->Release_Texture(packed.texture);
	device->Release_Texture(expanded.texture);
}

struct CtabEntry
{
	const char *name;
	std::uint32_t bank;
	std::uint32_t first;
	std::uint32_t count;
};

void Append_Ctab(std::vector<std::uint32_t> &words, std::uint32_t version, const std::vector<CtabEntry> &entries)
{
	std::vector<std::uint32_t> table(7 + entries.size() * 5, 0);
	table[0] = 28u;
	table[2] = version;
	table[3] = static_cast<std::uint32_t>(entries.size());
	table[4] = entries.empty() ? 0u : 28u;
	for (std::size_t i = 0; i < entries.size(); ++i)
	{
		const std::uint32_t nameOffset = static_cast<std::uint32_t>(table.size() * 4);
		table[7 + i * 5 + 0] = nameOffset;
		table[7 + i * 5 + 1] = (entries[i].bank & 0xffffu) | (entries[i].first << 16);
		table[7 + i * 5 + 2] = entries[i].count & 0xffffu;
		const std::size_t length = std::strlen(entries[i].name) + 1;
		const std::size_t paddedWords = (length + 3) / 4;
		const std::size_t startWord = table.size();
		table.resize(startWord + paddedWords, 0);
		std::memcpy(reinterpret_cast<std::uint8_t *>(table.data() + startWord), entries[i].name, length);
	}
	words.push_back(0x0000fffeu | (static_cast<std::uint32_t>(1 + table.size()) << 16));
	words.push_back(0x42415443u);
	words.insert(words.end(), table.begin(), table.end());
}

std::vector<std::uint8_t> Encode_Words(std::span<const std::uint32_t> words)
{
	std::vector<std::uint8_t> bytes(words.size() * 4);
	for (std::size_t i = 0; i < words.size(); ++i)
	{
		bytes[i * 4 + 0] = static_cast<std::uint8_t>(words[i] & 0xffu);
		bytes[i * 4 + 1] = static_cast<std::uint8_t>((words[i] >> 8) & 0xffu);
		bytes[i * 4 + 2] = static_cast<std::uint8_t>((words[i] >> 16) & 0xffu);
		bytes[i * 4 + 3] = static_cast<std::uint8_t>((words[i] >> 24) & 0xffu);
	}
	return bytes;
}

RetailFX::State Make_Const_State(std::uint32_t operation, std::uint32_t word)
{
	RetailFX::State state{};
	state.operation = operation;
	state.value.type = RetailFX::ValueType::Int;
	state.value.words = {word};
	return state;
}

RetailFX::Parameter Make_Sampler2D_Param(const char *name, const char *textureName, std::uint32_t addressMode,
	std::uint32_t filter)
{
	RetailFX::Parameter param{};
	param.value.name = name;
	param.value.type = RetailFX::ValueType::Sampler2D;
	RetailFX::State texRef{};
	texRef.operation = 164;
	texRef.value.type = RetailFX::ValueType::Texture;
	texRef.resourceUsage = RetailFX::ResourceUsage::Parameter;
	texRef.parameterReference = textureName;
	param.value.samplerStates.push_back(std::move(texRef));
	param.value.samplerStates.push_back(Make_Const_State(165, addressMode));
	param.value.samplerStates.push_back(Make_Const_State(166, addressMode));
	param.value.samplerStates.push_back(Make_Const_State(169, filter));
	param.value.samplerStates.push_back(Make_Const_State(170, filter));
	param.value.samplerStates.push_back(Make_Const_State(171, 0));
	return param;
}

RetailFX::Effect Make_Terrain_Effect()
{
	std::vector<std::uint32_t> vsWords;
	vsWords.push_back(0xfffe0200u);
	Append_Ctab(vsWords, 0xfffe0200u, {
		{"WorldViewProjection", 2, 0, 4},
		{"Cloud", 2, 4, 1}
	});
	vsWords.insert(vsWords.end(), {
		0x0200001fu, 0x80000000u, 0x900f0000u,
		0x0200001fu, 0x80000003u, 0x900f0001u,
		0x0200001fu, 0x8000000au, 0x900f0002u,
		0x0200001fu, 0x80000005u, 0x900f0003u,
		0x03000009u, 0xc0010000u, 0x90e40000u, 0xa0e40000u,
		0x03000009u, 0xc0020000u, 0x90e40000u, 0xa0e40001u,
		0x03000009u, 0xc0040000u, 0x90e40000u, 0xa0e40002u,
		0x03000009u, 0xc0080000u, 0x90e40000u, 0xa0e40003u,
		0x02000001u, 0xd00f0000u, 0x90e40002u,
		0x02000001u, 0xe00f0000u, 0x90e40003u,
		0x04000004u, 0xe0030001u, 0x90e40000u, 0xa0e40004u, 0xa0ee0004u,
		0x0000ffffu
	});

	std::vector<std::uint32_t> psPlain;
	psPlain.push_back(0xffff0200u);
	Append_Ctab(psPlain, 0xffff0200u, {
		{"BaseSampler", 3, 0, 1},
		{"CloudSampler", 3, 1, 1},
		{"MacroSampler", 3, 2, 1},
		{"ShroudSampler", 3, 3, 1}
	});
	psPlain.insert(psPlain.end(), {
		0x0200001fu, 0x80000000u, 0x900f0000u,
		0x0200001fu, 0x80000000u, 0xb0030000u,
		0x0200001fu, 0x80000000u, 0xb0030001u,
		0x0200001fu, 0x90000000u, 0xa00f0800u,
		0x0200001fu, 0x90000000u, 0xa00f0801u,
		0x0200001fu, 0x90000000u, 0xa00f0802u,
		0x0200001fu, 0x90000000u, 0xa00f0803u,
		0x03000042u, 0x800f0000u, 0xb0e40000u, 0xa0e40800u,
		0x03000042u, 0x800f0001u, 0xb0e40001u, 0xa0e40801u,
		0x03000042u, 0x800f0002u, 0xb0e40001u, 0xa0e40802u,
		0x03000042u, 0x800f0003u, 0xb0e40001u, 0xa0e40803u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80e40001u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80e40002u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80e40003u,
		0x03000005u, 0x800f0000u, 0x80e40000u, 0x90e40000u,
		0x02000001u, 0x800f0800u, 0x80e40000u,
		0x0000ffffu
	});

	std::vector<std::uint32_t> psShadow;
	psShadow.push_back(0xffff0200u);
	Append_Ctab(psShadow, 0xffff0200u, {
		{"BaseSampler", 3, 0, 1},
		{"CloudSampler", 3, 1, 1},
		{"MacroSampler", 3, 2, 1},
		{"ShroudSampler", 3, 3, 1},
		{"ShadowMapSampler", 3, 4, 1}
	});
	psShadow.insert(psShadow.end(), {
		0x0200001fu, 0x80000000u, 0x900f0000u,
		0x0200001fu, 0x80000000u, 0xb0030000u,
		0x0200001fu, 0x80000000u, 0xb0030001u,
		0x0200001fu, 0x90000000u, 0xa00f0800u,
		0x0200001fu, 0x90000000u, 0xa00f0801u,
		0x0200001fu, 0x90000000u, 0xa00f0802u,
		0x0200001fu, 0x90000000u, 0xa00f0803u,
		0x0200001fu, 0x90000000u, 0xa00f0804u,
		0x03000042u, 0x800f0000u, 0xb0e40000u, 0xa0e40800u,
		0x03000042u, 0x800f0001u, 0xb0e40001u, 0xa0e40801u,
		0x03000042u, 0x800f0002u, 0xb0e40001u, 0xa0e40802u,
		0x03000042u, 0x800f0003u, 0xb0e40001u, 0xa0e40803u,
		0x03000042u, 0x800f0004u, 0xb0e40001u, 0xa0e40804u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80e40001u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80e40002u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80e40003u,
		0x03000005u, 0x800f0000u, 0x80e40000u, 0x90e40000u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80000004u,
		0x02000001u, 0x800f0800u, 0x80e40000u,
		0x0000ffffu
	});

	RetailFX::Effect effect;
	effect.objects.push_back(Encode_Words(psPlain));
	effect.objects.push_back(Encode_Words(psShadow));

	effect.parameters.push_back(Make_Sampler2D_Param("BaseSampler", "BaseTexture", 3, 1));
	effect.parameters.push_back(Make_Sampler2D_Param("CloudSampler", "CloudTexture", 3, 1));
	effect.parameters.push_back(Make_Sampler2D_Param("MacroSampler", "MacroTexture", 3, 1));
	effect.parameters.push_back(Make_Sampler2D_Param("ShroudSampler", "ShroudTexture", 3, 1));
	effect.parameters.push_back(Make_Sampler2D_Param("ShadowMapSampler", "ShadowMap", 3, 1));

	RetailFX::Parameter psArray{};
	psArray.value.name = "PSDefault_Array";
	psArray.value.type = RetailFX::ValueType::PixelShader;
	psArray.value.elements.resize(10);
	psArray.value.elements[4].object = 0u;
	psArray.value.elements[9].object = 1u;
	effect.parameters.push_back(std::move(psArray));

	RetailFX::Pass pass;
	pass.name = "P0";
	for (const auto &[op, value] : std::array<std::pair<std::uint32_t, std::uint32_t>, 6>{{
		{0, 1}, {9, 4}, {8, 1}, {4, 0}, {14, 0}, {73, 7}}})
		pass.states.push_back(Make_Const_State(op, value));

	RetailFX::State vsState{};
	vsState.operation = 146;
	vsState.value.type = RetailFX::ValueType::VertexShader;
	vsState.resourceUsage = RetailFX::ResourceUsage::Program;
	vsState.resource = Encode_Words(vsWords);
	pass.states.push_back(std::move(vsState));

	RetailFX::State psState{};
	psState.operation = 147;
	psState.value.type = RetailFX::ValueType::PixelShader;
	psState.resourceUsage = RetailFX::ResourceUsage::ArraySelector;
	psState.parameterReference = "PSDefault_Array";
	pass.states.push_back(std::move(psState));

	RetailFX::Technique technique;
	technique.name = "Default";
	technique.passes.push_back(std::move(pass));
	effect.techniques.push_back(std::move(technique));
	return effect;
}

TextureId Make_Depth_Target(Device &device, std::uint32_t width, std::uint32_t height, PixelFormat &outFormat)
{
	outFormat = device.Caps().depth24Stencil8 ? PixelFormat::Depth24Stencil8 : PixelFormat::Depth32FloatStencil8;
	TextureDesc desc;
	desc.format = outFormat;
	desc.width = width;
	desc.height = height;
	desc.usage = TextureUsage::DepthTarget;
	desc.label = "terrain test depth";
	return device.Create_Texture(desc);
}

TextureId Upload_BGRA8_Texture(Device &device, std::uint32_t width, std::uint32_t height,
	const std::vector<std::uint8_t> &pixels, const char *label)
{
	TextureDesc desc;
	desc.format = PixelFormat::BGRA8;
	desc.width = width;
	desc.height = height;
	desc.usage = TextureUsage::Sampled | TextureUsage::CopyDestination;
	desc.label = label;
	const TextureId texture = device.Create_Texture(desc);
	if (!texture)
		return {};
	TextureRegion region;
	region.width = width;
	region.height = height;
	device.Upload_Texture(texture, region, pixels.data(), width * 4u, 0);
	return texture;
}

TextureId Upload_R32Float_Texture(Device &device, std::uint32_t width, std::uint32_t height,
	const std::vector<float> &values, const char *label)
{
	TextureDesc desc;
	desc.format = PixelFormat::R32Float;
	desc.width = width;
	desc.height = height;
	desc.usage = TextureUsage::Sampled | TextureUsage::CopyDestination;
	desc.label = label;
	const TextureId texture = device.Create_Texture(desc);
	if (!texture)
		return {};
	TextureRegion region;
	region.width = width;
	region.height = height;
	device.Upload_Texture(texture, region, values.data(), width * sizeof(float), 0);
	return texture;
}

void Push_Quad_Vertices(std::vector<W3DLayerTerrainVertex> &out, float x0, float y0, float x1, float y1, float z,
	float u, float v, std::uint32_t diffuse, std::uint32_t fill)
{
	out.push_back({{x0, y0, z}, {0.0f, 0.0f, 1.0f}, diffuse, {u, v}, fill});
	out.push_back({{x1, y0, z}, {0.0f, 0.0f, 1.0f}, diffuse, {u, v}, fill});
	out.push_back({{x1, y1, z}, {0.0f, 0.0f, 1.0f}, diffuse, {u, v}, fill});
	out.push_back({{x0, y1, z}, {0.0f, 0.0f, 1.0f}, diffuse, {u, v}, fill});
}

void Draw_Terrain_Depth_Prepass(Device &device, W3DLayerTerrainDraw &drawer, float z)
{
	struct DepthVertex
	{
		float x, y, z;
		float nx, ny, nz;
		float u1, v1, u2, v2;
	};
	const DepthVertex verts[4] = {
		{-1.0f, 1.0f, z, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f},
		{1.0f, 1.0f, z, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f},
		{1.0f, -1.0f, z, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f},
		{-1.0f, -1.0f, z, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f}
	};
	const std::uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
	const TransientAllocation vb = device.Allocate_Transient(BufferUsage::Vertex, sizeof(verts));
	const TransientAllocation ib = device.Allocate_Transient(BufferUsage::Index, sizeof(indices));
	ASSERT_TRUE(vb);
	ASSERT_TRUE(ib);
	std::memcpy(vb.cpu, verts, sizeof(verts));
	std::memcpy(ib.cpu, indices, sizeof(indices));

	W3DLayerFixedTerrainCall call;
	call.fvf = 0x212u;
	call.vertexBuffer = vb.buffer;
	call.vertexOffset = vb.offset;
	call.indexBuffer = ib.buffer;
	call.indexOffset = ib.offset;
	call.indexCount = 6;
	for (int i = 0; i < 4; ++i)
	{
		call.fixed.world[i][i] = 1.0f;
		call.fixed.view[i][i] = 1.0f;
		call.fixed.projection[i][i] = 1.0f;
	}
	call.fixed.render[136] = 1u;
	call.fixed.render[137] = 0u;
	call.fixed.stage[0][1] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	call.blend.enabled = false;
	call.blend.writeMask = 0;
	call.depthStencil.depthTest = true;
	call.depthStencil.depthWrite = true;
	call.depthStencil.depthCompare = CompareFunction::LessEqual;
	call.raster.cull = CullMode::None;
	call.label = "terrain depth prepass";
	std::string error;
	ASSERT_TRUE(drawer.Draw_Fixed(call, &error)) << error;
}

TEST(RenderTerrain, RetailTerrainBaseBlendThirdAndCliffFlip)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const TextureId colorTarget = Make_Color_Target(*device, size, size, "retail terrain color");
	const TextureId depthTarget = Make_Depth_Target(*device, size, size, depthFormat);
	ASSERT_TRUE(colorTarget);
	ASSERT_TRUE(depthTarget);

	std::vector<std::uint16_t> atlasPixels(4 * 4);
	for (int y = 0; y < 4; ++y)
		for (int x = 0; x < 4; ++x)
		{
			if (x < 2 && y < 2)
				atlasPixels[y * 4 + x] = Pack_A1R5G5B5(0, 248, 0, true);
			else if (x >= 2 && y < 2)
				atlasPixels[y * 4 + x] = Pack_A1R5G5B5(248, 0, 0, true);
			else
				atlasPixels[y * 4 + x] = Pack_A1R5G5B5(0, 0, 248, true);
		}
	const W3DLayerTerrainAtlas atlas = Create_Terrain_Atlas(*device, 4, 4, 1, atlasPixels.data(), true, &error);
	ASSERT_TRUE(atlas.texture) << error;

	const std::vector<std::uint8_t> cloudPixels = {255, 255, 255, 255};
	const std::vector<std::uint8_t> macroPixels = {204, 204, 204, 255};
	const TextureId cloudTex = Upload_BGRA8_Texture(*device, 1, 1, cloudPixels, "terrain cloud");
	const TextureId macroTex = Upload_BGRA8_Texture(*device, 1, 1, macroPixels, "terrain macro");
	const std::vector<float> shadowValues = {0.25f, 1.0f, 0.25f, 1.0f};
	const TextureId shadowTex = Upload_R32Float_Texture(*device, 2, 2, shadowValues, "terrain test shadow");
	ASSERT_TRUE(cloudTex);
	ASSERT_TRUE(macroTex);
	ASSERT_TRUE(shadowTex);

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	ASSERT_TRUE(drawer.Configure_Terrain_Effect(Make_Terrain_Effect(), &error)) << error;
	ASSERT_TRUE(drawer.Terrain_Effect_Ready(false));
	ASSERT_TRUE(drawer.Terrain_Effect_Ready(true));

	HeldArrays held(*device);
	const std::vector<std::uint32_t> quadIndices = {0, 1, 2, 0, 2, 3};
	constexpr std::uint64_t quadSerial = 1;
	constexpr std::uint64_t baseSerial = 10;
	constexpr std::uint64_t blendSerial = 11;

	std::vector<W3DLayerTerrainVertex> baseVerts;
	Push_Quad_Vertices(baseVerts, -1.0f, 1.0f, 1.0f, -1.0f, 0.5f, 0.25f, 0.25f, 0xffffffffu, 0xff80c0ffu);
	std::vector<W3DLayerTerrainVertex> blendVerts;
	Push_Quad_Vertices(blendVerts, 0.0f, 1.0f, 1.0f, -1.0f, 0.5f, 0.75f, 0.25f, 0x80ffffffu, 0x80ffffffu);

	const HeldWrite quadWrite = held.Write(quadSerial, 1, nullptr, 0, quadIndices.data(),
		static_cast<std::uint32_t>(quadIndices.size() * sizeof(std::uint32_t)));
	const HeldWrite baseWrite = held.Write(baseSerial, 1, baseVerts.data(),
		static_cast<std::uint32_t>(baseVerts.size() * sizeof(W3DLayerTerrainVertex)), nullptr, 0);
	const HeldWrite blendWrite = held.Write(blendSerial, 1, blendVerts.data(),
		static_cast<std::uint32_t>(blendVerts.size() * sizeof(W3DLayerTerrainVertex)), nullptr, 0);
	ASSERT_EQ(quadWrite.result, HeldWriteResult::Created);
	ASSERT_EQ(baseWrite.result, HeldWriteResult::Created);
	ASSERT_EQ(blendWrite.result, HeldWriteResult::Created);

	const RetailFX::SetBinding setBinding = [](const RetailFX::Binding &binding, std::span<RetailFX::Register> floats,
		std::span<int>) {
		if (binding.name == "WorldViewProjection" && floats.size() >= 4)
		{
			floats[0] = {1.0f, 0.0f, 0.0f, 0.0f};
			floats[1] = {0.0f, 1.0f, 0.0f, 0.0f};
			floats[2] = {0.0f, 0.0f, 1.0f, 0.0f};
			floats[3] = {0.0f, 0.0f, 0.0f, 1.0f};
		}
		else if (binding.name == "Cloud" && !floats.empty())
			floats[0] = {0.5f, -0.5f, 0.5f, 0.5f};
	};
	const auto getTexture = [&](std::string_view name) -> TextureId {
		if (name == "BaseTexture") return atlas.texture;
		if (name == "CloudTexture") return cloudTex;
		if (name == "MacroTexture") return macroTex;
		if (name == "ShadowMap") return shadowTex;
		return {};
	};

	auto runFrame = [&](bool shadowPass, std::span<const W3DLayerTerrainVertex> thirdVerts,
		std::span<const std::uint32_t> thirdIndices) {
		TargetFormats formats;
		formats.color[0] = PixelFormat::BGRA8;
		formats.colorCount = 1;
		formats.depth = depthFormat;
		const Viewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
		const ScissorRect scissor{0, 0, size, size};

		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = colorTarget;
		pass.color[0].load = LoadAction::Clear;
		pass.color[0].store = StoreAction::Store;
		pass.color[0].clearColor[0] = 0.0f;
		pass.color[0].clearColor[1] = 0.0f;
		pass.color[0].clearColor[2] = 0.0f;
		pass.color[0].clearColor[3] = 0.25f;
		pass.depth.texture = depthTarget;
		pass.depth.depthLoad = LoadAction::Clear;
		pass.depth.depthStore = StoreAction::Store;
		pass.depth.clearDepth = 1.0f;
		pass.label = shadowPass ? "retail terrain shadow frame" : "retail terrain plain frame";
		device->Begin_Pass(pass);
		drawer.Begin(formats, viewport, scissor);
		Draw_Terrain_Depth_Prepass(*device, drawer, 0.5f);

		const W3DLayerTerrainBlockDraw block{
			held.Vertex_Buffer(baseSerial), 6u,
			held.Vertex_Buffer(blendSerial), 6u
		};
		W3DLayerRetailTerrainCall call;
		call.shadowPass = shadowPass;
		call.quadIndices = held.Index_Buffer(quadSerial);
		call.blocks = std::span<const W3DLayerTerrainBlockDraw>(&block, 1);
		call.thirdVertices = thirdVerts;
		call.thirdIndices = thirdIndices;
		call.thirdAtlas = atlas.texture;
		call.setBinding = setBinding;
		call.getTexture = getTexture;
		EXPECT_TRUE(drawer.Draw_Retail_Terrain(call, &error)) << error;
		held.Mark_Drawn(quadSerial);
		held.Mark_Drawn(baseSerial);
		held.Mark_Drawn(blendSerial);
		drawer.End();
		device->End_Pass();
		device->End_Frame();
		return Read_Texture_Sync(*device, colorTarget, size, size, size * 4u);
	};

	const auto plainPixels = runFrame(false, {}, {});
	ASSERT_EQ(plainPixels.size(), size * size * 4u);
	const std::size_t leftPixel = (8 * size + 3) * 4;
	const std::size_t rightPixel = (8 * size + 12) * 4;
	EXPECT_NEAR(plainPixels[leftPixel + 1], 204, 4);
	EXPECT_NEAR(plainPixels[leftPixel + 2], 0, 4);
	EXPECT_NEAR(plainPixels[leftPixel + 3], 64, 2);
	EXPECT_NEAR(plainPixels[rightPixel + 1], 102, 6);
	EXPECT_NEAR(plainPixels[rightPixel + 2], 102, 6);
	EXPECT_NEAR(plainPixels[rightPixel + 3], 64, 2);

	std::vector<W3DLayerTerrainVertex> thirdVerts = {
		{{-1.0f, 1.0f, 0.5f}, {0.0f, 0.0f, 1.0f}, 0xffffffffu, {0.25f, 0.75f}, 0xffffffffu},
		{{0.0f, 1.0f, 0.5f}, {0.0f, 0.0f, 1.0f}, 0x00ffffffu, {0.25f, 0.75f}, 0x00ffffffu},
		{{0.0f, 0.0f, 0.5f}, {0.0f, 0.0f, 1.0f}, 0x00ffffffu, {0.25f, 0.75f}, 0x00ffffffu},
		{{-1.0f, 0.0f, 0.5f}, {0.0f, 0.0f, 1.0f}, 0x00ffffffu, {0.25f, 0.75f}, 0x00ffffffu}
	};
	const std::vector<std::uint32_t> cliffFlippedIndices = {1, 3, 0, 1, 2, 3};
	held.Next_Frame();
	const auto shadowPixels = runFrame(true, thirdVerts, cliffFlippedIndices);
	ASSERT_EQ(shadowPixels.size(), size * size * 4u);
	const std::size_t shadowLeftBottom = (12 * size + 3) * 4;
	const std::size_t shadowRightBottom = (12 * size + 12) * 4;
	const std::size_t cliffCornerTopLeft = (1 * size + 1) * 4;
	const std::size_t cliffOtherTri = (6 * size + 6) * 4;
	EXPECT_NEAR(shadowPixels[shadowLeftBottom + 1], 38, 4);
	EXPECT_GT(shadowPixels[shadowRightBottom + 1], shadowPixels[shadowLeftBottom + 1] * 2);
	EXPECT_LT(shadowPixels[shadowRightBottom + 1], 88u);
	EXPECT_GT(shadowPixels[cliffCornerTopLeft + 0], shadowPixels[cliffOtherTri + 0] + 15);
	EXPECT_EQ(drawer.Counts().terrainThirdDraws, 1u);

	held.Next_Frame();
	std::vector<W3DLayerTerrainVertex> editedBaseVerts;
	Push_Quad_Vertices(editedBaseVerts, -1.0f, 1.0f, 1.0f, -1.0f, 0.5f, 0.25f, 0.75f, 0xffffffffu, 0xffffffffu);
	const HeldWrite replaced = held.Write(baseSerial, 2, editedBaseVerts.data(),
		static_cast<std::uint32_t>(editedBaseVerts.size() * sizeof(W3DLayerTerrainVertex)), nullptr, 0);
	ASSERT_EQ(replaced.result, HeldWriteResult::Replaced);
	const auto editedPixels = runFrame(false, {}, {});
	EXPECT_GT(editedPixels[leftPixel + 0], 180u);
	EXPECT_LT(editedPixels[leftPixel + 1], 10u);

	device->Release_Texture(shadowTex);
	device->Release_Texture(macroTex);
	device->Release_Texture(cloudTex);
	device->Release_Texture(atlas.texture);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
}

TEST(RenderTerrain, SlopedRetailTerrainCoversItsDepthPrepass)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	if (!device->Caps().shaderPipelines)
		GTEST_SKIP() << "shader pipelines unavailable";

	constexpr std::uint32_t size = 64;
	constexpr float perspective = 0.25f;
	const auto color = Make_Color_Target(*device, size, size, "sloped terrain color");
	const auto white = Upload_BGRA8_Texture(*device, 1, 1, {255, 255, 255, 255}, "sloped terrain white");
	TextureDesc depthDesc;
	depthDesc.format = PixelFormat::Depth32FloatStencil8;
	depthDesc.width = size;
	depthDesc.height = size;
	depthDesc.usage = TextureUsage::DepthTarget;
	const auto depth = device->Create_Texture(depthDesc);
	ASSERT_TRUE(color && depth && white);

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	ASSERT_TRUE(drawer.Configure_Terrain_Effect(Make_Terrain_Effect(), &error)) << error;

	struct DepthVertex
	{
		float x, y, z, nx, ny, nz, u1, v1, u2, v2;
	};
	std::vector<DepthVertex> depthVertices;
	std::vector<W3DLayerTerrainVertex> baseVertices;
	std::vector<std::uint16_t> depthIndices;
	std::vector<std::uint32_t> retailIndices;
	constexpr std::array depths{0.35f, 0.62f, 0.81f};
	constexpr std::array rows{0.875f, 0.0f, -0.875f};
	for (std::size_t row = 0; row + 1 < rows.size(); ++row)
	{
		const auto first = static_cast<std::uint16_t>(baseVertices.size());
		const auto vertex = [&](float x, std::size_t edge) {
			const float z = depths[edge];
			const float w = 1.0f + perspective * z;
			depthVertices.push_back({x * w, rows[edge] * w, z, 0, 0, 1, 0, 0, 0, 0});
			baseVertices.push_back({{x * w, rows[edge] * w, z}, {0, 0, 1}, 0xff00ff00u, {0, 0}, 0xff00ff00u});
		};
		vertex(-0.875f, row);
		vertex(0.875f, row);
		vertex(0.875f, row + 1);
		vertex(-0.875f, row + 1);
		for (const unsigned index : {0u, 2u, 3u, 0u, 1u, 2u})
		{
			depthIndices.push_back(static_cast<std::uint16_t>(first + index));
			retailIndices.push_back(first + index);
		}
	}

	const DepthVertex occluder[] = {
		{-0.25f, 0.25f, 0.1f, 0, 0, 1, 0, 0, 0, 0},
		{0.25f, 0.25f, 0.1f, 0, 0, 1, 0, 0, 0, 0},
		{0.25f, -0.25f, 0.1f, 0, 0, 1, 0, 0, 0, 0},
		{-0.25f, -0.25f, 0.1f, 0, 0, 1, 0, 0, 0, 0},
	};
	const std::uint16_t occluderIndices[] = {0, 2, 3, 0, 1, 2};
	const auto drawDepth = [&](std::span<const DepthVertex> vertices, std::span<const std::uint16_t> indices, float offset) {
		const auto vb = device->Allocate_Transient(BufferUsage::Vertex, static_cast<std::uint32_t>(vertices.size_bytes()));
		const auto ib = device->Allocate_Transient(BufferUsage::Index, static_cast<std::uint32_t>(indices.size_bytes()));
		ASSERT_TRUE(vb && ib);
		std::memcpy(vb.cpu, vertices.data(), vertices.size_bytes());
		std::memcpy(ib.cpu, indices.data(), indices.size_bytes());
		W3DLayerTerrainDepthCall call;
		call.fvf = 0x212u;
		call.vertexBuffer = vb.buffer;
		call.vertexOffset = vb.offset;
		call.indexBuffer = ib.buffer;
		call.indexOffset = ib.offset;
		call.indexCount = static_cast<std::uint32_t>(indices.size());
		for (unsigned i = 0; i < 4; ++i)
			call.world[i][i] = call.view[i][i] = call.projection[i][i] = 1.0f;
		call.projection[2][3] = perspective;
		call.projection[3][2] = offset;
		call.cull = CullMode::None;
		ASSERT_TRUE(drawer.Draw_Depth_Prepass(call, &error)) << error;
	};

	HeldArrays held(*device);
	ASSERT_EQ(held.Write(1, 1, nullptr, 0, retailIndices.data(),
		static_cast<std::uint32_t>(retailIndices.size() * sizeof(retailIndices[0]))).result, HeldWriteResult::Created);
	ASSERT_EQ(held.Write(2, 1, baseVertices.data(),
		static_cast<std::uint32_t>(baseVertices.size() * sizeof(baseVertices[0])), nullptr, 0).result, HeldWriteResult::Created);
	for (auto &vertex : baseVertices)
		vertex.diffuse = vertex.fill = 0x8000ffffu;
	ASSERT_EQ(held.Write(3, 1, baseVertices.data(),
		static_cast<std::uint32_t>(baseVertices.size() * sizeof(baseVertices[0])), nullptr, 0).result, HeldWriteResult::Created);
	const auto indexCount = static_cast<std::uint32_t>(retailIndices.size());
	const W3DLayerTerrainBlockDraw block{held.Vertex_Buffer(2), indexCount, held.Vertex_Buffer(3), indexCount};
	W3DLayerRetailTerrainCall call;
	call.quadIndices = held.Index_Buffer(1);
	call.blocks = std::span<const W3DLayerTerrainBlockDraw>(&block, 1);
	call.setBinding = [](const RetailFX::Binding &binding, std::span<RetailFX::Register> values, std::span<int>) {
		if (binding.name != "WorldViewProjection" || values.size() < 4)
			return;
		values[0] = {1, 0, 0, 0};
		values[1] = {0, 1, 0, 0};
		values[2] = {0, 0, 1, 0};
		values[3] = {0, 0, perspective, 1};
	};
	call.getTexture = [&](std::string_view) { return white; };

	const auto render = [&](bool prepass, float offset) {
		TargetFormats formats;
		formats.color[0] = PixelFormat::BGRA8;
		formats.colorCount = 1;
		formats.depth = depthDesc.format;
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = color;
		pass.color[0].load = LoadAction::Clear;
		pass.color[0].clearColor[0] = 0.25f;
		pass.depth.texture = depth;
		pass.depth.depthLoad = LoadAction::Clear;
		pass.depth.clearDepth = 1.0f;
		device->Begin_Frame();
		device->Begin_Pass(pass);
		drawer.Begin(formats, {0, 0, size, size, 0, 1}, {0, 0, size, size});
		if (prepass)
		{
			drawDepth(depthVertices, depthIndices, offset);
			drawDepth(occluder, occluderIndices, 0.0f);
		}
		EXPECT_TRUE(drawer.Draw_Retail_Terrain(call, &error)) << error;
		drawer.End();
		device->End_Pass();
		device->End_Frame();
		return Read_Texture_Sync(*device, color, size, size, size * 4u);
	};

	const auto authoredOnly = render(false, 0.0f);
	ASSERT_EQ(authoredOnly.size(), size * size * 4u);
	for (const float offset : {0.0f, -4.0e-7f})
	{
		SCOPED_TRACE(offset);
		const auto combined = render(true, offset);
		ASSERT_EQ(combined.size(), authoredOnly.size());
		unsigned visible = 0, changed = 0;
		for (unsigned y = 8; y < 56; ++y)
			for (unsigned x = 8; x < 56; ++x)
			{
				const auto pixel = (y * size + x) * 4u;
				if ((x >= 22 && x < 42) && (y >= 22 && y < 42))
					continue;
				visible += authoredOnly[pixel + 1] > 128;
				changed += std::memcmp(&authoredOnly[pixel], &combined[pixel], 3) != 0;
			}
		EXPECT_GT(visible, 1700u);
		EXPECT_EQ(changed, 0u);
		const auto center = (size / 2 * size + size / 2) * 4u;
		EXPECT_GT(authoredOnly[center + 1], 128u);
		EXPECT_EQ(combined[center + 1], 0u);
		EXPECT_NEAR(combined[center + 2], 64u, 1u);
	}
}

RetailFX::Effect Make_Vegetation_Effect()
{
	std::vector<std::uint32_t> vsWords;
	vsWords.push_back(0xfffe0200u);
	Append_Ctab(vsWords, 0xfffe0200u, {
		{"WorldViewProjection", 2, 0, 4},
		{"SwayOffsets", 2, 4, 2},
		{"Shroud", 2, 6, 1}
	});
	vsWords.insert(vsWords.end(), {
		0x0200001fu, 0x80000000u, 0x900f0000u,
		0x0200001fu, 0x80000003u, 0x900f0001u,
		0x0200001fu, 0x80000005u, 0x900f0002u,
		0x0200001fu, 0x80010005u, 0x900f0003u,
		0x0200001fu, 0x8000000au, 0x900f0004u,
		0x04000004u, 0x80070000u, 0x90000003u, 0xa0e40005u, 0x90e40000u,
		0x02000001u, 0x80080000u, 0x90ff0000u,
		0x03000009u, 0xc0010000u, 0x80e40000u, 0xa0e40000u,
		0x03000009u, 0xc0020000u, 0x80e40000u, 0xa0e40001u,
		0x03000009u, 0xc0040000u, 0x80e40000u, 0xa0e40002u,
		0x03000009u, 0xc0080000u, 0x80e40000u, 0xa0e40003u,
		0x02000001u, 0xd00f0000u, 0x90e40004u,
		0x02000001u, 0xe00f0000u, 0x90e40002u,
		0x04000004u, 0xe0030001u, 0x80e40000u, 0xa0e40006u, 0xa0ee0006u,
		0x0000ffffu
	});

	std::vector<std::uint32_t> psWords;
	psWords.push_back(0xffff0200u);
	Append_Ctab(psWords, 0xffff0200u, {
		{"BaseSampler", 3, 0, 1},
		{"ShroudSampler", 3, 1, 1},
		{"CloudSampler", 3, 2, 1}
	});
	psWords.insert(psWords.end(), {
		0x0200001fu, 0x80000000u, 0x900f0000u,
		0x0200001fu, 0x80000000u, 0xb0030000u,
		0x0200001fu, 0x80000000u, 0xb0030001u,
		0x0200001fu, 0x90000000u, 0xa00f0800u,
		0x0200001fu, 0x90000000u, 0xa00f0801u,
		0x0200001fu, 0x90000000u, 0xa00f0802u,
		0x03000042u, 0x800f0000u, 0xb0e40000u, 0xa0e40800u,
		0x03000042u, 0x800f0001u, 0xb0e40001u, 0xa0e40801u,
		0x03000042u, 0x800f0002u, 0xb0e40001u, 0xa0e40802u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80e40001u,
		0x03000005u, 0x80070000u, 0x80e40000u, 0x80e40002u,
		0x03000005u, 0x800f0000u, 0x80e40000u, 0x90e40000u,
		0x02000001u, 0x800f0800u, 0x80e40000u,
		0x0000ffffu
	});

	RetailFX::Effect effect;
	effect.objects.push_back(Encode_Words(psWords));
	effect.parameters.push_back(Make_Sampler2D_Param("BaseSampler", "BaseTexture", 3, 1));
	effect.parameters.push_back(Make_Sampler2D_Param("ShroudSampler", "ShroudTexture", 3, 1));
	effect.parameters.push_back(Make_Sampler2D_Param("CloudSampler", "CloudTexture", 3, 1));

	RetailFX::Parameter psArray{};
	psArray.value.name = "PS_Array";
	psArray.value.type = RetailFX::ValueType::PixelShader;
	psArray.value.elements.resize(1);
	psArray.value.elements[0].object = 0u;
	effect.parameters.push_back(std::move(psArray));

	RetailFX::Pass pass;
	pass.name = "P0";
	for (const auto &[op, value] : std::array<std::pair<std::uint32_t, std::uint32_t>, 7>{{
		{0, 1}, {3, 1}, {9, 4}, {4, 1}, {10, 128}, {11, 7}, {14, 0}}})
		pass.states.push_back(Make_Const_State(op, value));

	RetailFX::State vsState{};
	vsState.operation = 146;
	vsState.value.type = RetailFX::ValueType::VertexShader;
	vsState.resourceUsage = RetailFX::ResourceUsage::Program;
	vsState.resource = Encode_Words(vsWords);
	pass.states.push_back(std::move(vsState));

	RetailFX::State psState{};
	psState.operation = 147;
	psState.value.type = RetailFX::ValueType::PixelShader;
	psState.resourceUsage = RetailFX::ResourceUsage::ArraySelector;
	psState.parameterReference = "PS_Array";
	pass.states.push_back(std::move(psState));

	RetailFX::Technique technique;
	technique.name = "Default";
	technique.passes.push_back(std::move(pass));
	effect.techniques.push_back(std::move(technique));
	return effect;
}

TEST(RenderTerrain, RetailVegetationSwayAndAlphaTest)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const TextureId colorTarget = Make_Color_Target(*device, size, size, "vegetation color");
	const TextureId depthTarget = Make_Depth_Target(*device, size, size, depthFormat);
	ASSERT_TRUE(colorTarget);
	ASSERT_TRUE(depthTarget);

	std::vector<std::uint8_t> treePixels(4 * 4 * 4, 0);
	for (int y = 0; y < 4; ++y)
		for (int x = 0; x < 4; ++x)
		{
			const std::size_t at = static_cast<std::size_t>(y * 4 + x) * 4;
			treePixels[at + 0] = 0;
			treePixels[at + 1] = 255;
			treePixels[at + 2] = 0;
			treePixels[at + 3] = y < 2 ? 0 : 255;
		}
	const TextureId treeAtlas = Upload_BGRA8_Texture(*device, 4, 4, treePixels, "tree atlas");
	const TextureId shroudTex = Upload_BGRA8_Texture(*device, 1, 1, {128, 128, 128, 255}, "tree shroud");
	const TextureId cloudTex = Upload_BGRA8_Texture(*device, 1, 1, {204, 204, 204, 255}, "tree cloud");
	ASSERT_TRUE(treeAtlas);
	ASSERT_TRUE(shroudTex);
	ASSERT_TRUE(cloudTex);

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	ASSERT_TRUE(drawer.Configure_Vegetation_Effect(Make_Vegetation_Effect(), &error)) << error;
	ASSERT_TRUE(drawer.Vegetation_Effect_Ready());

	const std::vector<W3DLayerVegetationVertex> vertices = {
		{{-0.75f, 0.75f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}, {1.0f, 0.0f}, 0xffffffffu},
		{{-0.25f, 0.75f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}, {1.0f, 0.0f}, 0xffffffffu},
		{{-0.25f, -0.75f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, 0xffffffffu},
		{{-0.75f, -0.75f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}, {1.0f, 0.0f}, 0xffffffffu}
	};
	const std::vector<std::uint16_t> indices = {0, 1, 2, 0, 2, 3};

	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	formats.depth = depthFormat;
	const Viewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, size, size};

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = colorTarget;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.color[0].clearColor[0] = 0.8f;
	pass.color[0].clearColor[1] = 0.0f;
	pass.color[0].clearColor[2] = 0.0f;
	pass.color[0].clearColor[3] = 1.0f;
	pass.depth.texture = depthTarget;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::Store;
	pass.depth.clearDepth = 1.0f;
	pass.label = "retail vegetation frame";
	device->Begin_Pass(pass);
	drawer.Begin(formats, viewport, scissor);

	W3DLayerVegetationCall call;
	call.vertices = vertices;
	call.indices = indices;
	call.setBinding = [](const RetailFX::Binding &binding, std::span<RetailFX::Register> floats, std::span<int>) {
		if (binding.name == "WorldViewProjection" && floats.size() >= 4)
		{
			floats[0] = {1.0f, 0.0f, 0.0f, 0.0f};
			floats[1] = {0.0f, 1.0f, 0.0f, 0.0f};
			floats[2] = {0.0f, 0.0f, 1.0f, 0.0f};
			floats[3] = {0.0f, 0.0f, 0.0f, 1.0f};
		}
		else if (binding.name == "SwayOffsets" && floats.size() >= 2)
		{
			floats[0] = {0.0f, 0.0f, 0.0f, 0.0f};
			floats[1] = {0.75f, 0.0f, 0.0f, 0.0f};
		}
		else if (binding.name == "Shroud" && !floats.empty())
			floats[0] = {0.5f, -0.5f, 0.5f, 0.5f};
	};
	call.getTexture = [&](std::string_view name) -> TextureId {
		if (name == "BaseTexture") return treeAtlas;
		if (name == "ShroudTexture") return shroudTex;
		if (name == "CloudTexture") return cloudTex;
		return {};
	};
	ASSERT_TRUE(drawer.Draw_Retail_Vegetation(call, &error)) << error;
	drawer.End();
	device->End_Pass();
	device->End_Frame();

	const auto pixels = Read_Texture_Sync(*device, colorTarget, size, size, size * 4u);
	ASSERT_EQ(pixels.size(), size * size * 4u);
	const std::size_t unswayedLeft = (11 * size + 4) * 4;
	const std::size_t cutoutTopRight = (4 * size + 10) * 4;
	const std::size_t opaqueBottomRight = (11 * size + 10) * 4;
	EXPECT_GT(pixels[unswayedLeft + 2], 180u);
	EXPECT_LT(pixels[unswayedLeft + 1], 10u);
	EXPECT_GT(pixels[cutoutTopRight + 2], 180u);
	EXPECT_LT(pixels[cutoutTopRight + 1], 10u);
	EXPECT_NEAR(pixels[opaqueBottomRight + 1], 102, 5);
	EXPECT_LT(pixels[opaqueBottomRight + 2], 10u);
	EXPECT_EQ(drawer.Counts().vegetationDraws, 1u);

	device->Release_Texture(cloudTex);
	device->Release_Texture(shroudTex);
	device->Release_Texture(treeAtlas);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
}

void Fill_Identity(float (&m)[4][4])
{
	std::memset(m, 0, sizeof(m));
	m[0][0] = 1.0f;
	m[1][1] = 1.0f;
	m[2][2] = 1.0f;
	m[3][3] = 1.0f;
}

void Fill_Camera_To_Unit_UV(float (&m)[4][4])
{
	std::memset(m, 0, sizeof(m));
	m[0][0] = 0.5f;
	m[1][1] = -0.5f;
	m[2][2] = 1.0f;
	m[3][0] = 0.5f;
	m[3][1] = 0.5f;
	m[3][3] = 1.0f;
}

struct XyzNUv2Vertex
{
	float x, y, z;
	float nx, ny, nz;
	float u1, v1, u2, v2;
};

struct XyzNDUv2Vertex
{
	float x, y, z;
	float nx, ny, nz;
	std::uint32_t diffuse;
	float u1, v1, u2, v2;
};

struct XyzDUv1Vertex
{
	float x, y, z;
	std::uint32_t diffuse;
	float u1, v1;
};

void Draw_Solid_Terrain_Quad(Device &device, W3DLayerTerrainDraw &drawer, float z, std::uint32_t diffuseBGRA)
{
	const XyzDUv1Vertex verts[4] = {
		{-1.0f, 1.0f, z, diffuseBGRA, 0.0f, 0.0f},
		{1.0f, 1.0f, z, diffuseBGRA, 1.0f, 0.0f},
		{1.0f, -1.0f, z, diffuseBGRA, 1.0f, 1.0f},
		{-1.0f, -1.0f, z, diffuseBGRA, 0.0f, 1.0f}
	};
	const std::uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
	const TransientAllocation vb = device.Allocate_Transient(BufferUsage::Vertex, sizeof(verts));
	const TransientAllocation ib = device.Allocate_Transient(BufferUsage::Index, sizeof(indices));
	ASSERT_TRUE(vb);
	ASSERT_TRUE(ib);
	std::memcpy(vb.cpu, verts, sizeof(verts));
	std::memcpy(ib.cpu, indices, sizeof(indices));

	W3DLayerFixedTerrainCall call;
	call.fvf = 0x142u;
	call.vertexBuffer = vb.buffer;
	call.vertexOffset = vb.offset;
	call.indexBuffer = ib.buffer;
	call.indexOffset = ib.offset;
	call.indexCount = 6;
	Fill_Identity(call.fixed.world);
	Fill_Identity(call.fixed.view);
	Fill_Identity(call.fixed.projection);
	call.fixed.render[136] = 1u;
	call.fixed.render[137] = 0u;
	call.fixed.render[141] = 1u;
	call.fixed.render[145] = 1u;
	call.fixed.stage[0][1] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	call.fixed.stage[0][2] = RetailShader::StageArgument::Diffuse;
	call.fixed.stage[0][4] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	call.fixed.stage[0][5] = RetailShader::StageArgument::Diffuse;
	call.fixed.stage[1][1] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	call.blend.enabled = false;
	call.blend.writeMask = ColorWriteAll;
	call.depthStencil.depthTest = true;
	call.depthStencil.depthWrite = false;
	call.depthStencil.depthCompare = CompareFunction::LessEqual;
	call.raster.cull = CullMode::None;
	call.label = "terrain solid base";
	std::string error;
	ASSERT_TRUE(drawer.Draw_Fixed(call, &error)) << error;
}

TEST(RenderTerrain, TerrainShroudCameraSpaceProjectionAndDirtyUpdate)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const TextureId colorTarget = Make_Color_Target(*device, size, size, "shroud color");
	const TextureId depthTarget = Make_Depth_Target(*device, size, size, depthFormat);
	ASSERT_TRUE(colorTarget);
	ASSERT_TRUE(depthTarget);

	TextureRequest shroudReq;
	shroudReq.width = 4;
	shroudReq.height = 4;
	shroudReq.requestedLevels = 1;
	shroudReq.legacyFormat = LegacyFormat::R5G6B5;
	shroudReq.role = TextureRole::Sampled;
	shroudReq.copyDestination = true;
	shroudReq.label = "terrain shroud r5g6b5";
	TexturePlan shroudPlan;
	ASSERT_TRUE(Build_Texture_Plan(shroudReq, device->Caps(), shroudPlan, &error)) << error;
	const TextureId shroudTex = device->Create_Texture(shroudPlan.desc);
	ASSERT_TRUE(shroudTex);

	std::vector<std::uint16_t> shroudCpu(4 * 4, 0x0000u);
	for (int y = 0; y < 4; ++y)
		for (int x = 2; x < 4; ++x)
			shroudCpu[y * 4 + x] = 0xffffu;
	TextureRegion fullRegion;
	fullRegion.width = 4;
	fullRegion.height = 4;
	ASSERT_TRUE(Upload_Shroud_Dirty_Rect(*device, shroudTex, LegacyFormat::R5G6B5, 4, 4, fullRegion,
		shroudCpu.data(), 4 * sizeof(std::uint16_t), &error)) << error;

	const XyzNUv2Vertex terrainVerts[4] = {
		{-1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f},
		{1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f},
		{1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f},
		{-1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f}
	};
	const std::uint16_t terrainIndices[6] = {0, 1, 2, 0, 2, 3};
	const BufferId terrainVb = device->Create_Buffer({BufferUsage::Vertex, sizeof(terrainVerts), terrainVerts, "shroud vb"});
	const BufferId terrainIb = device->Create_Buffer({BufferUsage::Index, sizeof(terrainIndices), terrainIndices, "shroud ib"});
	ASSERT_TRUE(terrainVb);
	ASSERT_TRUE(terrainIb);

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	auto renderShroudFrame = [&]() {
		TargetFormats formats;
		formats.color[0] = PixelFormat::BGRA8;
		formats.colorCount = 1;
		formats.depth = depthFormat;
		const Viewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
		const ScissorRect scissor{0, 0, size, size};

		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = colorTarget;
		pass.color[0].load = LoadAction::Clear;
		pass.color[0].store = StoreAction::Store;
		pass.depth.texture = depthTarget;
		pass.depth.depthLoad = LoadAction::Clear;
		pass.depth.depthStore = StoreAction::Store;
		pass.depth.clearDepth = 1.0f;
		pass.label = "terrain shroud frame";
		device->Begin_Pass(pass);
		drawer.Begin(formats, viewport, scissor);

		W3DLayerTerrainDepthCall depthCall;
		depthCall.vertexBuffer = terrainVb;
		depthCall.indexBuffer = terrainIb;
		depthCall.indexCount = 6;
		Fill_Identity(depthCall.world);
		Fill_Identity(depthCall.view);
		Fill_Identity(depthCall.projection);
		EXPECT_TRUE(drawer.Draw_Depth_Prepass(depthCall, &error)) << error;

		Draw_Solid_Terrain_Quad(*device, drawer, 0.5f, 0xff00cc00u);

		W3DLayerTerrainShroudCall shroudCall;
		shroudCall.vertexBuffer = terrainVb;
		shroudCall.indexBuffer = terrainIb;
		shroudCall.indexCount = 6;
		Fill_Identity(shroudCall.world);
		Fill_Identity(shroudCall.view);
		Fill_Identity(shroudCall.projection);
		Fill_Camera_To_Unit_UV(shroudCall.shroudProjection);
		shroudCall.shroudTexture = shroudTex;
		shroudCall.filterLinear = false;
		EXPECT_TRUE(drawer.Draw_Shroud_Pass(shroudCall, &error)) << error;

		drawer.End();
		device->End_Pass();
		device->End_Frame();
		return Read_Texture_Sync(*device, colorTarget, size, size, size * 4u);
	};

	const auto frame1 = renderShroudFrame();
	ASSERT_EQ(frame1.size(), size * size * 4u);
	const std::size_t leftPx = (8 * size + 3) * 4;
	const std::size_t rightPx = (8 * size + 12) * 4;
	EXPECT_LT(frame1[leftPx + 1], 10u);
	EXPECT_NEAR(frame1[rightPx + 1], 204, 4);
	EXPECT_LT(frame1[rightPx + 2], 10u);
	EXPECT_LT(frame1[rightPx + 0], 10u);

	for (int y = 0; y < 4; ++y)
		for (int x = 0; x < 2; ++x)
			shroudCpu[y * 4 + x] = 0xffffu;
	TextureRegion leftDirty;
	leftDirty.x = 0;
	leftDirty.y = 0;
	leftDirty.width = 2;
	leftDirty.height = 4;
	ASSERT_TRUE(Upload_Shroud_Dirty_Rect(*device, shroudTex, LegacyFormat::R5G6B5, 4, 4, leftDirty,
		shroudCpu.data(), 4 * sizeof(std::uint16_t), &error)) << error;

	const auto frame2 = renderShroudFrame();
	EXPECT_NEAR(frame2[leftPx + 1], 204, 4);
	EXPECT_LT(frame2[leftPx + 2], 10u);
	EXPECT_EQ(drawer.Counts().terrainDepthDraws, 2u);
	EXPECT_EQ(drawer.Counts().shroudDraws, 2u);

	device->Release_Buffer(terrainIb);
	device->Release_Buffer(terrainVb);
	device->Release_Texture(shroudTex);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
}

TEST(RenderTerrain, TerrainShoreDestAlphaOnly)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const TextureId colorTarget = Make_Color_Target(*device, size, size, "shore color");
	const TextureId depthTarget = Make_Depth_Target(*device, size, size, depthFormat);
	ASSERT_TRUE(colorTarget);
	ASSERT_TRUE(depthTarget);

	std::vector<std::uint8_t> lutPixels(256 * 4);
	for (int x = 0; x < 256; ++x)
	{
		const int alpha = x > 200 ? 200 : x;
		lutPixels[x * 4 + 0] = 255;
		lutPixels[x * 4 + 1] = 255;
		lutPixels[x * 4 + 2] = 255;
		lutPixels[x * 4 + 3] = static_cast<std::uint8_t>(alpha);
	}
	const TextureId destAlphaLut = Upload_BGRA8_Texture(*device, 256, 1, lutPixels, "dest alpha lut");
	ASSERT_TRUE(destAlphaLut);

	const XyzNDUv2Vertex shoreVerts[4] = {
		{-1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0u, 0.0f, 0.0f, 0.0f, 0.0f},
		{1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0u, 1.0f, 0.0f, 0.0f, 0.0f},
		{1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0u, 1.0f, 0.0f, 0.0f, 0.0f},
		{-1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0u, 0.0f, 0.0f, 0.0f, 0.0f}
	};
	const std::uint16_t shoreIndices[6] = {0, 1, 2, 0, 2, 3};

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	formats.depth = depthFormat;
	const Viewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, size, size};

	device->Begin_Frame();
	const TransientAllocation vb = device->Allocate_Transient(BufferUsage::Vertex, sizeof(shoreVerts));
	const TransientAllocation ib = device->Allocate_Transient(BufferUsage::Index, sizeof(shoreIndices));
	ASSERT_TRUE(vb);
	ASSERT_TRUE(ib);
	std::memcpy(vb.cpu, shoreVerts, sizeof(shoreVerts));
	std::memcpy(ib.cpu, shoreIndices, sizeof(shoreIndices));

	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = colorTarget;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.depth.texture = depthTarget;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::Store;
	pass.depth.clearDepth = 1.0f;
	pass.label = "terrain shore frame";
	device->Begin_Pass(pass);
	drawer.Begin(formats, viewport, scissor);
	Draw_Terrain_Depth_Prepass(*device, drawer, 0.5f);
	Draw_Solid_Terrain_Quad(*device, drawer, 0.5f, 0xff28b450u);

	W3DLayerTerrainShoreCall shoreCall;
	shoreCall.vertexBuffer = vb.buffer;
	shoreCall.vertexOffset = vb.offset;
	shoreCall.indexBuffer = ib.buffer;
	shoreCall.indexOffset = ib.offset;
	shoreCall.indexCount = 6;
	Fill_Identity(shoreCall.world);
	Fill_Identity(shoreCall.view);
	Fill_Identity(shoreCall.projection);
	shoreCall.destAlphaLut = destAlphaLut;
	ASSERT_TRUE(drawer.Draw_Shore_Pass(shoreCall, &error)) << error;

	drawer.End();
	device->End_Pass();
	device->End_Frame();

	const auto pixels = Read_Texture_Sync(*device, colorTarget, size, size, size * 4u);
	ASSERT_EQ(pixels.size(), size * size * 4u);
	for (std::uint32_t x = 0; x < size; ++x)
	{
		const std::size_t at = (8 * size + x) * 4;
		EXPECT_NEAR(pixels[at + 0], 80, 2);
		EXPECT_NEAR(pixels[at + 1], 180, 2);
		EXPECT_NEAR(pixels[at + 2], 40, 2);
	}
	EXPECT_LT(pixels[(8 * size + 1) * 4 + 3], 40u);
	EXPECT_NEAR(pixels[(8 * size + 7) * 4 + 3], 120, 12);
	EXPECT_NEAR(pixels[(8 * size + 14) * 4 + 3], 200, 4);
	EXPECT_EQ(drawer.Counts().shoreDraws, 1u);

	device->Release_Texture(destAlphaLut);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
}

TEST(RenderTerrain, TerrainRoadsCameraSpaceNoise)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const TextureId colorTarget = Make_Color_Target(*device, size, size, "road color");
	const TextureId depthTarget = Make_Depth_Target(*device, size, size, depthFormat);
	ASSERT_TRUE(colorTarget);
	ASSERT_TRUE(depthTarget);

	const TextureId roadTex = Upload_BGRA8_Texture(*device, 1, 1, {255, 255, 255, 204}, "road base");
	const std::vector<std::uint8_t> noise1Data = {
		64, 64, 64, 255,   255, 255, 255, 255,
		64, 64, 64, 255,   255, 255, 255, 255
	};
	const std::vector<std::uint8_t> noise2Data = {
		128, 128, 128, 255,   128, 128, 128, 255,
		255, 255, 255, 255,   255, 255, 255, 255
	};
	const TextureId noise1Tex = Upload_BGRA8_Texture(*device, 2, 2, noise1Data, "road cloud noise");
	const TextureId noise2Tex = Upload_BGRA8_Texture(*device, 2, 2, noise2Data, "road macro noise");
	ASSERT_TRUE(roadTex);
	ASSERT_TRUE(noise1Tex);
	ASSERT_TRUE(noise2Tex);

	const XyzDUv1Vertex roadVerts[4] = {
		{-1.0f, 1.0f, 0.5f, 0xffffffffu, 0.5f, 0.5f},
		{1.0f, 1.0f, 0.5f, 0xffffffffu, 0.5f, 0.5f},
		{1.0f, -1.0f, 0.5f, 0xffffffffu, 0.5f, 0.5f},
		{-1.0f, -1.0f, 0.5f, 0xffffffffu, 0.5f, 0.5f}
	};
	const std::uint16_t roadIndices[6] = {0, 1, 2, 0, 2, 3};
	const BufferId roadVb = device->Create_Buffer({BufferUsage::Vertex, sizeof(roadVerts), roadVerts, "road vb"});
	const BufferId roadIb = device->Create_Buffer({BufferUsage::Index, sizeof(roadIndices), roadIndices, "road ib"});
	ASSERT_TRUE(roadVb);
	ASSERT_TRUE(roadIb);

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	formats.depth = depthFormat;
	const Viewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, size, size};

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = colorTarget;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.depth.texture = depthTarget;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::Store;
	pass.depth.clearDepth = 1.0f;
	pass.label = "terrain road frame";
	device->Begin_Pass(pass);
	drawer.Begin(formats, viewport, scissor);
	Draw_Terrain_Depth_Prepass(*device, drawer, 0.5f);
	Draw_Solid_Terrain_Quad(*device, drawer, 0.5f, 0xff006400u);

	W3DLayerTerrainRoadCall roadCall;
	roadCall.fvf = 0x142u;
	roadCall.vertexBuffer = roadVb;
	roadCall.indexBuffer = roadIb;
	roadCall.indexCount = 6;
	Fill_Identity(roadCall.world);
	Fill_Identity(roadCall.view);
	Fill_Identity(roadCall.projection);
	roadCall.baseTexture = roadTex;
	roadCall.noise1Texture = noise1Tex;
	Fill_Camera_To_Unit_UV(roadCall.noise1Matrix);
	roadCall.noise2Texture = noise2Tex;
	Fill_Camera_To_Unit_UV(roadCall.noise2Matrix);
	roadCall.isBlend3 = false;
	ASSERT_TRUE(drawer.Draw_Road_Or_Blend3_Pass(roadCall, &error)) << error;

	drawer.End();
	device->End_Pass();
	device->End_Frame();

	const auto pixels = Read_Texture_Sync(*device, colorTarget, size, size, size * 4u);
	ASSERT_EQ(pixels.size(), size * size * 4u);
	const std::size_t bottomLeft = (12 * size + 3) * 4;
	const std::size_t bottomRight = (12 * size + 12) * 4;
	const std::size_t topRight = (3 * size + 12) * 4;
	EXPECT_GT(pixels[bottomRight + 2], pixels[bottomLeft + 2] * 2);
	EXPECT_GT(pixels[bottomRight + 2], pixels[topRight + 2] + 40);
	EXPECT_GT(pixels[bottomRight + 1], pixels[bottomRight + 2] + 10);
	EXPECT_EQ(drawer.Counts().roadDraws, 2u);

	device->Release_Buffer(roadIb);
	device->Release_Buffer(roadVb);
	device->Release_Texture(noise2Tex);
	device->Release_Texture(noise1Tex);
	device->Release_Texture(roadTex);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
}

TEST(RenderTerrain, TerrainBlend3CameraSpaceNoise)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const TextureId colorTarget = Make_Color_Target(*device, size, size, "blend3 color");
	const TextureId depthTarget = Make_Depth_Target(*device, size, size, depthFormat);
	ASSERT_TRUE(colorTarget);
	ASSERT_TRUE(depthTarget);

	const std::vector<std::uint16_t> redAtlasPixels(4 * 4, Pack_A1R5G5B5(248, 0, 0, true));
	const W3DLayerTerrainAtlas redAtlas = Create_Terrain_Atlas(*device, 4, 4, 1, redAtlasPixels.data(), true, &error);
	ASSERT_TRUE(redAtlas.texture) << error;

	const std::vector<std::uint8_t> noiseData = {
		80, 80, 80, 255,     80, 80, 80, 255,
		255, 255, 255, 255,  255, 255, 255, 255
	};
	const TextureId noiseTex = Upload_BGRA8_Texture(*device, 2, 2, noiseData, "blend3 noise");
	ASSERT_TRUE(noiseTex);

	const XyzNDUv2Vertex blendVerts[4] = {
		{-1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0xffffffffu, 0.5f, 0.5f, 0.0f, 0.0f},
		{1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0x00ffffffu, 0.5f, 0.5f, 0.0f, 0.0f},
		{1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0x00ffffffu, 0.5f, 0.5f, 0.0f, 0.0f},
		{-1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0xffffffffu, 0.5f, 0.5f, 0.0f, 0.0f}
	};
	const std::uint16_t blendIndices[6] = {1, 3, 0, 1, 2, 3};

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	formats.depth = depthFormat;
	const Viewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, size, size};

	device->Begin_Frame();
	const TransientAllocation vb = device->Allocate_Transient(BufferUsage::Vertex, sizeof(blendVerts));
	const TransientAllocation ib = device->Allocate_Transient(BufferUsage::Index, sizeof(blendIndices));
	ASSERT_TRUE(vb);
	ASSERT_TRUE(ib);
	std::memcpy(vb.cpu, blendVerts, sizeof(blendVerts));
	std::memcpy(ib.cpu, blendIndices, sizeof(blendIndices));

	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = colorTarget;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.depth.texture = depthTarget;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::Store;
	pass.depth.clearDepth = 1.0f;
	pass.label = "terrain blend3 frame";
	device->Begin_Pass(pass);
	drawer.Begin(formats, viewport, scissor);
	Draw_Terrain_Depth_Prepass(*device, drawer, 0.5f);
	Draw_Solid_Terrain_Quad(*device, drawer, 0.5f, 0xff0000b4u);

	W3DLayerTerrainRoadCall blendCall;
	blendCall.fvf = 0x252u;
	blendCall.vertexBuffer = vb.buffer;
	blendCall.vertexOffset = vb.offset;
	blendCall.indexBuffer = ib.buffer;
	blendCall.indexOffset = ib.offset;
	blendCall.indexCount = 6;
	Fill_Identity(blendCall.world);
	Fill_Identity(blendCall.view);
	Fill_Identity(blendCall.projection);
	blendCall.baseTexture = redAtlas.texture;
	blendCall.noise1Texture = noiseTex;
	Fill_Camera_To_Unit_UV(blendCall.noise1Matrix);
	blendCall.isBlend3 = true;
	blendCall.clampBase = true;
	ASSERT_TRUE(drawer.Draw_Road_Or_Blend3_Pass(blendCall, &error)) << error;

	drawer.End();
	device->End_Pass();
	device->End_Frame();

	const auto pixels = Read_Texture_Sync(*device, colorTarget, size, size, size * 4u);
	ASSERT_EQ(pixels.size(), size * size * 4u);
	const std::size_t topLeft = (2 * size + 1) * 4;
	const std::size_t bottomLeft = (13 * size + 1) * 4;
	const std::size_t midRight = (8 * size + 15) * 4;
	EXPECT_GT(pixels[bottomLeft + 2], pixels[topLeft + 2] + 100);
	EXPECT_GT(pixels[midRight + 0], 150u);
	EXPECT_LT(pixels[midRight + 2], 30u);
	EXPECT_EQ(drawer.Counts().blend3Draws, 1u);

	device->Release_Texture(noiseTex);
	device->Release_Texture(redAtlas.texture);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
}

TEST(RenderTerrain, TerrainScorchesAndTracksAlphaBlend)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const TextureId colorTarget = Make_Color_Target(*device, size, size, "decal color");
	const TextureId depthTarget = Make_Depth_Target(*device, size, size, depthFormat);
	ASSERT_TRUE(colorTarget);
	ASSERT_TRUE(depthTarget);

	const TextureId scorchTex = Upload_BGRA8_Texture(*device, 1, 1, {20, 20, 20, 204}, "scorch tex");
	const TextureId trackTex = Upload_BGRA8_Texture(*device, 1, 1, {40, 40, 40, 255}, "track tex");
	ASSERT_TRUE(scorchTex);
	ASSERT_TRUE(trackTex);

	const XyzDUv1Vertex scorchVerts[4] = {
		{-1.0f, 1.0f, 0.5f, 0xffffffffu, 0.0f, 0.0f},
		{0.0f, 1.0f, 0.5f, 0xffffffffu, 1.0f, 0.0f},
		{0.0f, -1.0f, 0.5f, 0xffffffffu, 1.0f, 1.0f},
		{-1.0f, -1.0f, 0.5f, 0xffffffffu, 0.0f, 1.0f}
	};
	const XyzDUv1Vertex trackVerts[8] = {
		{0.25f, 0.75f, 0.5f, 0xffffffffu, 0.0f, 0.0f},
		{0.75f, 0.75f, 0.5f, 0xffffffffu, 1.0f, 0.0f},
		{0.75f, 0.25f, 0.5f, 0xffffffffu, 1.0f, 1.0f},
		{0.25f, 0.25f, 0.5f, 0xffffffffu, 0.0f, 1.0f},
		{0.25f, -0.25f, 0.5f, 0x80ffffffu, 0.0f, 0.0f},
		{0.75f, -0.25f, 0.5f, 0x80ffffffu, 1.0f, 0.0f},
		{0.75f, -0.75f, 0.5f, 0x80ffffffu, 1.0f, 1.0f},
		{0.25f, -0.75f, 0.5f, 0x80ffffffu, 0.0f, 1.0f}
	};
	const std::uint16_t quadIndices[6] = {0, 1, 2, 0, 2, 3};
	const BufferId scorchVb = device->Create_Buffer({BufferUsage::Vertex, sizeof(scorchVerts), scorchVerts, "scorch vb"});
	const BufferId trackVb = device->Create_Buffer({BufferUsage::Vertex, sizeof(trackVerts), trackVerts, "track vb"});
	const BufferId quadIb = device->Create_Buffer({BufferUsage::Index, sizeof(quadIndices), quadIndices, "decal ib"});
	ASSERT_TRUE(scorchVb);
	ASSERT_TRUE(trackVb);
	ASSERT_TRUE(quadIb);

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	formats.depth = depthFormat;
	const Viewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, size, size};

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = colorTarget;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.depth.texture = depthTarget;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::Store;
	pass.depth.clearDepth = 1.0f;
	pass.label = "terrain decals frame";
	device->Begin_Pass(pass);
	drawer.Begin(formats, viewport, scissor);
	Draw_Terrain_Depth_Prepass(*device, drawer, 0.5f);
	Draw_Solid_Terrain_Quad(*device, drawer, 0.5f, 0xffc8c8c8u);

	W3DLayerTerrainDecalCall scorchCall;
	scorchCall.vertexBuffer = scorchVb;
	scorchCall.indexBuffer = quadIb;
	scorchCall.indexCount = 6;
	Fill_Identity(scorchCall.world);
	Fill_Identity(scorchCall.view);
	Fill_Identity(scorchCall.projection);
	scorchCall.texture = scorchTex;
	scorchCall.sampler = RetailShadowLayer::Terrain_Scorch_Sampler(true, false);
	scorchCall.isTrack = false;
	ASSERT_TRUE(drawer.Draw_Scorch_Or_Track_Pass(scorchCall, &error)) << error;

	W3DLayerTerrainDecalCall track0;
	track0.vertexBuffer = trackVb;
	track0.indexBuffer = quadIb;
	track0.indexCount = 6;
	track0.baseVertex = 0;
	Fill_Identity(track0.world);
	Fill_Identity(track0.view);
	Fill_Identity(track0.projection);
	track0.texture = trackTex;
	track0.isTrack = true;
	ASSERT_TRUE(drawer.Draw_Scorch_Or_Track_Pass(track0, &error)) << error;

	W3DLayerTerrainDecalCall track1 = track0;
	track1.baseVertex = 4;
	ASSERT_TRUE(drawer.Draw_Scorch_Or_Track_Pass(track1, &error)) << error;

	drawer.End();
	device->End_Pass();
	device->End_Frame();

	const auto pixels = Read_Texture_Sync(*device, colorTarget, size, size, size * 4u);
	ASSERT_EQ(pixels.size(), size * size * 4u);
	const std::size_t scorchPx = (8 * size + 3) * 4;
	const std::size_t bareTerrainPx = (8 * size + 12) * 4;
	const std::size_t trackOpaquePx = (4 * size + 12) * 4;
	const std::size_t trackFadedPx = (12 * size + 12) * 4;
	EXPECT_NEAR(pixels[scorchPx + 2], 56, 4);
	EXPECT_NEAR(pixels[bareTerrainPx + 2], 200, 3);
	EXPECT_NEAR(pixels[trackOpaquePx + 2], 40, 4);
	EXPECT_NEAR(pixels[trackFadedPx + 2], 120, 6);
	EXPECT_EQ(drawer.Counts().scorchDraws, 1u);
	EXPECT_EQ(drawer.Counts().trackDraws, 2u);

	device->Release_Buffer(quadIb);
	device->Release_Buffer(trackVb);
	device->Release_Buffer(scorchVb);
	device->Release_Texture(trackTex);
	device->Release_Texture(scorchTex);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
}

TEST(RenderTerrain, ProjectedDecalsBlendOnlyInFrontOfTerrain)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const auto color = Make_Color_Target(*device, size, size, "projected decal color");
	const auto depth = Make_Depth_Target(*device, size, size, depthFormat);
	const auto texture = Upload_BGRA8_Texture(*device, 1, 1, {60, 60, 60, 128}, "projected decal texture");
	ASSERT_TRUE(color);
	ASSERT_TRUE(depth);
	ASSERT_TRUE(texture);

	const XyzDUv1Vertex vertices[] = {
		{-1.0f, 1.0f, 0.4f, 0xffffffffu, 0.0f, 0.0f},
		{0.0f, 1.0f, 0.4f, 0xffffffffu, 1.0f, 0.0f},
		{0.0f, -1.0f, 0.4f, 0xffffffffu, 1.0f, 1.0f},
		{-1.0f, -1.0f, 0.4f, 0xffffffffu, 0.0f, 1.0f},
		{0.0f, 1.0f, 0.6f, 0xffffffffu, 0.0f, 0.0f},
		{1.0f, 1.0f, 0.6f, 0xffffffffu, 1.0f, 0.0f},
		{1.0f, -1.0f, 0.6f, 0xffffffffu, 1.0f, 1.0f},
		{0.0f, -1.0f, 0.6f, 0xffffffffu, 0.0f, 1.0f}
	};
	const std::uint16_t indices[] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
	const auto vb = device->Create_Buffer({BufferUsage::Vertex, sizeof(vertices), vertices, "projected decal vertices"});
	const auto ib = device->Create_Buffer({BufferUsage::Index, sizeof(indices), indices, "projected decal indices"});
	ASSERT_TRUE(vb);
	ASSERT_TRUE(ib);

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	TargetFormats formats;
	formats.colorCount = 1;
	formats.color[0] = PixelFormat::BGRA8;
	formats.depth = depthFormat;
	const Viewport viewport{0.0f, 0.0f, float(size), float(size), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, size, size};
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = color;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.depth.texture = depth;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.clearDepth = 1.0f;
	pass.label = "projected decal frame";

	W3DLayerTerrainDecalCall call;
	call.fvf = RetailShadowLayer::DecalFvf;
	call.vertexBuffer = vb;
	call.indexBuffer = ib;
	call.indexCount = static_cast<std::uint32_t>(std::size(indices));
	call.texture = texture;
	call.sampler.mipFilter = MipFilter::None;
	Fill_Identity(call.world);
	Fill_Identity(call.view);
	Fill_Identity(call.projection);

	using RetailShadowLayer::DecalBlend;
	const std::pair<DecalBlend, int> cases[] = {
		{DecalBlend::Multiplicative, 24}, {DecalBlend::Alpha, 80}, {DecalBlend::Additive, 160}
	};
	for (const auto &[blend, expected] : cases)
	{
		SCOPED_TRACE(static_cast<unsigned>(blend));
		device->Begin_Frame();
		device->Begin_Pass(pass);
		drawer.Begin(formats, viewport, scissor);
		Draw_Terrain_Depth_Prepass(*device, drawer, 0.5f);
		Draw_Solid_Terrain_Quad(*device, drawer, 0.5f, 0xff646464u);
		ASSERT_TRUE(drawer.Draw_Projected_Decal(call, blend, &error)) << error;
		drawer.End();
		device->End_Pass();
		device->End_Frame();

		const auto pixels = Read_Texture_Sync(*device, color, size, size, size * 4u);
		ASSERT_EQ(pixels.size(), size * size * 4u);
		EXPECT_NEAR(pixels[(8 * size + 3) * 4 + 2], expected, 3);
		EXPECT_NEAR(pixels[(8 * size + 12) * 4 + 2], 100, 3);
		EXPECT_EQ(drawer.Counts().projectedDecalDraws[static_cast<std::size_t>(blend)], 1u);
	}
	device->Release_Buffer(ib);
	device->Release_Buffer(vb);
	device->Release_Texture(texture);
	device->Release_Texture(depth);
	device->Release_Texture(color);
}

void Expect_Matrix_Near(const float (&actual)[4][4], const float (&expected)[4][4], float tolerance)
{
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
		{
			const float scale = std::max(1.0f, std::max(std::abs(actual[r][c]), std::abs(expected[r][c])));
			EXPECT_NEAR(actual[r][c], expected[r][c], tolerance * scale) << "row=" << r << " col=" << c;
		}
}

void Make_Camera_View_And_Inverse(float yaw, float pitch, float eyeX, float eyeY, float eyeZ,
	float (&viewRowMajor)[4][4], float (&invViewRowMajor)[4][4])
{
	const float cy = std::cos(yaw);
	const float sy = std::sin(yaw);
	const float cp = std::cos(pitch);
	const float sp = std::sin(pitch);

	const float r00 = cy;
	const float r01 = -sy * cp;
	const float r02 = sy * sp;
	const float r10 = sy;
	const float r11 = cy * cp;
	const float r12 = -cy * sp;
	const float r20 = 0.0f;
	const float r21 = sp;
	const float r22 = cp;

	invViewRowMajor[0][0] = r00;
	invViewRowMajor[0][1] = r10;
	invViewRowMajor[0][2] = r20;
	invViewRowMajor[0][3] = 0.0f;
	invViewRowMajor[1][0] = r01;
	invViewRowMajor[1][1] = r11;
	invViewRowMajor[1][2] = r21;
	invViewRowMajor[1][3] = 0.0f;
	invViewRowMajor[2][0] = r02;
	invViewRowMajor[2][1] = r12;
	invViewRowMajor[2][2] = r22;
	invViewRowMajor[2][3] = 0.0f;
	invViewRowMajor[3][0] = eyeX;
	invViewRowMajor[3][1] = eyeY;
	invViewRowMajor[3][2] = eyeZ;
	invViewRowMajor[3][3] = 1.0f;

	viewRowMajor[0][0] = r00;
	viewRowMajor[0][1] = r01;
	viewRowMajor[0][2] = r02;
	viewRowMajor[0][3] = 0.0f;
	viewRowMajor[1][0] = r10;
	viewRowMajor[1][1] = r11;
	viewRowMajor[1][2] = r12;
	viewRowMajor[1][3] = 0.0f;
	viewRowMajor[2][0] = r20;
	viewRowMajor[2][1] = r21;
	viewRowMajor[2][2] = r22;
	viewRowMajor[2][3] = 0.0f;
	viewRowMajor[3][0] = -(r00 * eyeX + r10 * eyeY + r20 * eyeZ);
	viewRowMajor[3][1] = -(r01 * eyeX + r11 * eyeY + r21 * eyeZ);
	viewRowMajor[3][2] = -(r02 * eyeX + r12 * eyeY + r22 * eyeZ);
	viewRowMajor[3][3] = 1.0f;
}

bool Invert_4x4_RowMajor(const float (&m)[4][4], float (&inv)[4][4])
{
	double a[4][8] = {};
	for (unsigned r = 0; r < 4; ++r)
	{
		for (unsigned c = 0; c < 4; ++c)
			a[r][c] = m[r][c];
		a[r][r + 4] = 1.0;
	}
	for (unsigned col = 0; col < 4; ++col)
	{
		unsigned pivot = col;
		for (unsigned r = col + 1; r < 4; ++r)
			if (std::abs(a[r][col]) > std::abs(a[pivot][col]))
				pivot = r;
		if (std::abs(a[pivot][col]) < 1e-12)
			return false;
		if (pivot != col)
			for (unsigned c = 0; c < 8; ++c)
				std::swap(a[col][c], a[pivot][c]);
		const double div = a[col][col];
		for (unsigned c = 0; c < 8; ++c)
			a[col][c] /= div;
		for (unsigned r = 0; r < 4; ++r)
		{
			if (r == col)
				continue;
			const double factor = a[r][col];
			for (unsigned c = 0; c < 8; ++c)
				a[r][c] -= factor * a[col][c];
		}
	}
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			inv[r][c] = static_cast<float>(a[r][c + 4]);
	return true;
}

void Multiply_4x4_Ref(const float (&a)[4][4], const float (&b)[4][4], float (&out)[4][4])
{
	float r[4][4] = {};
	for (unsigned i = 0; i < 4; ++i)
		for (unsigned j = 0; j < 4; ++j)
			r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
	std::memcpy(out, r, sizeof(out));
}

TEST(RenderTerrain, TerrainViewportMatchesCameraApply)
{
	W3DLayerTerrainViewportInput full;
	full.minX = 0.0f;
	full.minY = 0.0f;
	full.maxX = 1.0f;
	full.maxY = 1.0f;
	full.targetWidth = 1280;
	full.targetHeight = 720;
	full.minDepth = 0.0f;
	full.maxDepth = 1.0f;
	Viewport vp;
	ScissorRect scissor;
	ASSERT_TRUE(Compute_Terrain_Viewport(full, vp, scissor));
	EXPECT_FLOAT_EQ(vp.x, 0.0f);
	EXPECT_FLOAT_EQ(vp.y, 0.0f);
	EXPECT_FLOAT_EQ(vp.width, 1280.0f);
	EXPECT_FLOAT_EQ(vp.height, 720.0f);
	EXPECT_FLOAT_EQ(vp.minDepth, 0.0f);
	EXPECT_FLOAT_EQ(vp.maxDepth, 1.0f);
	EXPECT_EQ(scissor.x, 0);
	EXPECT_EQ(scissor.y, 0);
	EXPECT_EQ(scissor.width, 1280u);
	EXPECT_EQ(scissor.height, 720u);

	W3DLayerTerrainViewportInput tactical;
	tactical.minX = 0.05f;
	tactical.minY = 0.025f;
	tactical.maxX = 0.95f;
	tactical.maxY = 0.8125f;
	tactical.targetWidth = 1024;
	tactical.targetHeight = 768;
	tactical.minDepth = 0.05f;
	tactical.maxDepth = 0.95f;
	ASSERT_TRUE(Compute_Terrain_Viewport(tactical, vp, scissor));
	const unsigned int legacyX = static_cast<unsigned int>(tactical.minX * static_cast<float>(tactical.targetWidth));
	const unsigned int legacyY = static_cast<unsigned int>(tactical.minY * static_cast<float>(tactical.targetHeight));
	const unsigned int legacyW = static_cast<unsigned int>((tactical.maxX - tactical.minX) * static_cast<float>(tactical.targetWidth));
	const unsigned int legacyH = static_cast<unsigned int>((tactical.maxY - tactical.minY) * static_cast<float>(tactical.targetHeight));
	EXPECT_FLOAT_EQ(vp.x, static_cast<float>(legacyX));
	EXPECT_FLOAT_EQ(vp.y, static_cast<float>(legacyY));
	EXPECT_FLOAT_EQ(vp.width, static_cast<float>(legacyW));
	EXPECT_FLOAT_EQ(vp.height, static_cast<float>(legacyH));
	EXPECT_FLOAT_EQ(vp.minDepth, 0.05f);
	EXPECT_FLOAT_EQ(vp.maxDepth, 0.95f);
	EXPECT_EQ(scissor.x, static_cast<std::int32_t>(legacyX));
	EXPECT_EQ(scissor.y, static_cast<std::int32_t>(legacyY));
	EXPECT_EQ(scissor.width, legacyW);
	EXPECT_EQ(scissor.height, legacyH);

	W3DLayerTerrainViewportInput empty = tactical;
	empty.maxX = empty.minX;
	EXPECT_FALSE(Compute_Terrain_Viewport(empty, vp, scissor));
}

TEST(RenderTerrain, TerrainProjectionMatchesLegacyCamera)
{
	const float zNear = 10.0f;
	const float zFar = 2500.0f;
	float wwPersp[4][4] = {};
	wwPersp[0][0] = 1.6f;
	wwPersp[1][1] = 2.133333f;
	wwPersp[2][2] = -(zFar + zNear) / (zFar - zNear);
	wwPersp[2][3] = -(2.0f * zFar * zNear) / (zFar - zNear);
	wwPersp[3][2] = -1.0f;

	float actual[4][4] = {};
	Compute_D3D_Projection_From_WW(wwPersp, zNear, zFar, true, 0, actual);

	float legacyCol[4][4] = {};
	std::memcpy(legacyCol, wwPersp, sizeof(legacyCol));
	const float oozdiff = static_cast<float>(1.0 / (zFar - zNear));
	legacyCol[2][2] = -zFar * oozdiff;
	legacyCol[2][3] = -(zFar * zNear) * oozdiff;
	float legacyRow[4][4] = {};
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			legacyRow[r][c] = legacyCol[c][r];
	Expect_Matrix_Near(actual, legacyRow, 1e-6f);

	float actualBiased[4][4] = {};
	Compute_D3D_Projection_From_WW(wwPersp, zNear, zFar, true, 4, actualBiased);
	float legacyBiased[4][4] = {};
	std::memcpy(legacyBiased, legacyRow, sizeof(legacyBiased));
	legacyBiased[2][2] -= (4.0f / 16.0f) * (1.0f / (zFar - zNear)) * legacyBiased[3][2];
	Expect_Matrix_Near(actualBiased, legacyBiased, 1e-6f);

	float wwOrtho[4][4] = {};
	wwOrtho[0][0] = 0.004f;
	wwOrtho[1][1] = 0.005f;
	wwOrtho[2][2] = -2.0f / (zFar - zNear);
	wwOrtho[2][3] = -(zFar + zNear) / (zFar - zNear);
	wwOrtho[3][3] = 1.0f;
	float actualOrtho[4][4] = {};
	Compute_D3D_Projection_From_WW(wwOrtho, zNear, zFar, false, 0, actualOrtho);
	float legacyOrtho[4][4] = {};
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			legacyOrtho[r][c] = wwOrtho[c][r];
	legacyOrtho[2][2] = -oozdiff;
	legacyOrtho[3][2] = -zNear * oozdiff;
	Expect_Matrix_Near(actualOrtho, legacyOrtho, 1e-6f);
}

TEST(RenderTerrain, ShroudProjectionMatchesLegacyShader)
{
	float view[4][4] = {};
	float invView[4][4] = {};
	Make_Camera_View_And_Inverse(0.62f, -0.78f, 1420.5f, 985.25f, 340.0f, view, invView);

	float legacyInv[4][4] = {};
	ASSERT_TRUE(Invert_4x4_RowMajor(view, legacyInv));
	Expect_Matrix_Near(invView, legacyInv, 1e-4f);

	W3DLayerShroudProjectionInput input;
	input.cellWidth = 20.0f;
	input.cellHeight = 20.0f;
	input.drawOriginX = 120.0f;
	input.drawOriginY = 80.0f;
	input.textureWidth = 128;
	input.textureHeight = 128;
	input.hasMap = true;

	float actual[4][4] = {};
	ASSERT_TRUE(Compute_Shroud_Projection_Matrix(invView, input, actual));

	float legacyOffset[4][4] = {};
	Fill_Identity(legacyOffset);
	legacyOffset[3][0] = -input.drawOriginX + input.cellWidth;
	legacyOffset[3][1] = -input.drawOriginY + input.cellHeight;
	float legacyScale[4][4] = {};
	Fill_Identity(legacyScale);
	legacyScale[0][0] = 1.0f / (input.cellWidth * static_cast<float>(input.textureWidth));
	legacyScale[1][1] = 1.0f / (input.cellHeight * static_cast<float>(input.textureHeight));
	float temp[4][4] = {};
	float legacy[4][4] = {};
	Multiply_4x4_Ref(legacyInv, legacyOffset, temp);
	Multiply_4x4_Ref(temp, legacyScale, legacy);
	Expect_Matrix_Near(actual, legacy, 1e-5f);

	const float worldPt[4] = {1520.0f, 1060.0f, 42.0f, 1.0f};
	float camPt[4] = {};
	for (unsigned c = 0; c < 4; ++c)
		camPt[c] = worldPt[0] * view[0][c] + worldPt[1] * view[1][c] + worldPt[2] * view[2][c] + worldPt[3] * view[3][c];
	const float u = camPt[0] * actual[0][0] + camPt[1] * actual[1][0] + camPt[2] * actual[2][0] + camPt[3] * actual[3][0];
	const float v = camPt[0] * actual[0][1] + camPt[1] * actual[1][1] + camPt[2] * actual[2][1] + camPt[3] * actual[3][1];
	EXPECT_NEAR(u, (worldPt[0] - input.drawOriginX + input.cellWidth) / (input.cellWidth * input.textureWidth), 1e-4f);
	EXPECT_NEAR(v, (worldPt[1] - input.drawOriginY + input.cellHeight) / (input.cellHeight * input.textureHeight), 1e-4f);
}

TEST(RenderTerrain, RoadNoiseProjectionsMatchLegacyShader)
{
	float view[4][4] = {};
	float invView[4][4] = {};
	Make_Camera_View_And_Inverse(-0.45f, -0.82f, 2100.0f, 1650.0f, 410.0f, view, invView);

	float legacyInv[4][4] = {};
	ASSERT_TRUE(Invert_4x4_RowMajor(view, legacyInv));

	const std::array<float, 4> cloudUV = {1.0f / 720.0f, 1.0f / 640.0f, 0.3125f, 0.6875f};
	float actualNoise1[4][4] = {};
	Compute_Noise1_Projection_Matrix(invView, cloudUV, actualNoise1);

	float legacyScale1[4][4] = {};
	Fill_Identity(legacyScale1);
	legacyScale1[0][0] = cloudUV[0];
	legacyScale1[1][1] = cloudUV[1];
	float legacyOffset1[4][4] = {};
	Fill_Identity(legacyOffset1);
	legacyOffset1[3][0] = cloudUV[2];
	legacyOffset1[3][1] = cloudUV[3];
	float temp1[4][4] = {};
	float legacyNoise1[4][4] = {};
	Multiply_4x4_Ref(legacyInv, legacyScale1, temp1);
	Multiply_4x4_Ref(temp1, legacyOffset1, legacyNoise1);
	Expect_Matrix_Near(actualNoise1, legacyNoise1, 1e-5f);

	W3DLayerNoise2ProjectionInput stretched;
	stretched.macroStretched = true;
	stretched.hasRetailEnvironment = true;
	stretched.xExtent = 320;
	stretched.yExtent = 260;
	stretched.borderSize = 20;
	stretched.mapXYFactor = 10.0f;
	float actualStretched[4][4] = {};
	Compute_Noise2_Projection_Matrix(invView, stretched, actualStretched);
	float legacyScaleS[4][4] = {};
	Fill_Identity(legacyScaleS);
	legacyScaleS[0][0] = 1.0f / ((320 - 40 - 1) * 10.0f);
	legacyScaleS[1][1] = 1.0f / ((260 - 40 - 1) * 10.0f);
	float legacyStretched[4][4] = {};
	Multiply_4x4_Ref(legacyInv, legacyScaleS, legacyStretched);
	Expect_Matrix_Near(actualStretched, legacyStretched, 1e-5f);

	W3DLayerNoise2ProjectionInput retailRepeat = stretched;
	retailRepeat.macroStretched = false;
	float actualRetail[4][4] = {};
	Compute_Noise2_Projection_Matrix(invView, retailRepeat, actualRetail);
	float legacyScaleR[4][4] = {};
	Fill_Identity(legacyScaleR);
	legacyScaleR[0][0] = 1.0f / 660.0f;
	legacyScaleR[1][1] = 1.0f / 660.0f;
	float legacyRetail[4][4] = {};
	Multiply_4x4_Ref(legacyInv, legacyScaleR, legacyRetail);
	Expect_Matrix_Near(actualRetail, legacyRetail, 1e-5f);

	W3DLayerNoise2ProjectionInput legacyRepeat = retailRepeat;
	legacyRepeat.hasRetailEnvironment = false;
	float actualLegacy[4][4] = {};
	Compute_Noise2_Projection_Matrix(invView, legacyRepeat, actualLegacy);
	float legacyScaleL[4][4] = {};
	Fill_Identity(legacyScaleL);
	legacyScaleL[0][0] = 1.0f / (63.0f * 10.0f / 2.0f);
	legacyScaleL[1][1] = 1.0f / (63.0f * 10.0f / 2.0f);
	float legacyRepeated[4][4] = {};
	Multiply_4x4_Ref(legacyInv, legacyScaleL, legacyRepeated);
	Expect_Matrix_Near(actualLegacy, legacyRepeated, 1e-5f);
}

TEST(RenderTerrain, Blend3AndVegetationIssuedStateMatchesLegacy)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr std::uint32_t size = 16;
	PixelFormat depthFormat = PixelFormat::Depth24Stencil8;
	const TextureId colorTarget = Make_Color_Target(*device, size, size, "state color");
	const TextureId depthTarget = Make_Depth_Target(*device, size, size, depthFormat);
	const TextureId tex = Upload_BGRA8_Texture(*device, 2, 2, std::vector<std::uint8_t>(16, 255), "state tex");
	ASSERT_TRUE(colorTarget);
	ASSERT_TRUE(depthTarget);
	ASSERT_TRUE(tex);

	SamplerDesc expectedBlend3Base;
	expectedBlend3Base.addressU = AddressMode::Clamp;
	expectedBlend3Base.addressV = AddressMode::Clamp;
	expectedBlend3Base.minFilter = Filter::Nearest;
	expectedBlend3Base.magFilter = Filter::Nearest;
	expectedBlend3Base.mipFilter = MipFilter::None;
	const SamplerId blend3BaseSampler = device->Create_Sampler(expectedBlend3Base);

	SamplerDesc expectedNoise;
	expectedNoise.addressU = AddressMode::Wrap;
	expectedNoise.addressV = AddressMode::Wrap;
	expectedNoise.minFilter = Filter::Linear;
	expectedNoise.magFilter = Filter::Linear;
	expectedNoise.mipFilter = MipFilter::None;
	const SamplerId noiseSampler = device->Create_Sampler(expectedNoise);

	SamplerDesc expectedVegBase;
	expectedVegBase.addressU = AddressMode::Clamp;
	expectedVegBase.addressV = AddressMode::Clamp;
	expectedVegBase.minFilter = Filter::Anisotropic;
	expectedVegBase.magFilter = Filter::Anisotropic;
	expectedVegBase.mipFilter = MipFilter::Linear;
	expectedVegBase.maxAnisotropy = 2u;
	const SamplerId vegBaseSampler = device->Create_Sampler(expectedVegBase);

	struct CapturedDraw
	{
		std::string label;
		std::uint8_t writeMask = 0;
		BlendFactor destinationAlpha = BlendFactor::Zero;
		SamplerId sampler0;
		SamplerId sampler1;
	};
	struct Recorder final : DrawRecorder
	{
		std::vector<CapturedDraw> draws;
		void Frame(std::uint32_t) override {}
		void Record(const DrawRecord &record) override
		{
			CapturedDraw item;
			item.label = record.pipelineDesc && record.pipelineDesc->label ? record.pipelineDesc->label : "";
			if (record.pipelineDesc)
			{
				item.writeMask = record.pipelineDesc->blend[0].writeMask;
				item.destinationAlpha = record.pipelineDesc->blend[0].destinationAlpha;
			}
			if (record.pixelTextures)
			{
				item.sampler0 = record.pixelTextures[0].sampler;
				item.sampler1 = record.pixelTextures[1].sampler;
			}
			draws.push_back(std::move(item));
		}
		void Name_Texture(TextureId, const char *) override {}
	} recorder;
	device->Set_Recorder(&recorder);

	const XyzNDUv2Vertex blendVerts[4] = {
		{-1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0xffffffffu, 0.0f, 0.0f, 0.0f, 0.0f},
		{1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0xffffffffu, 1.0f, 0.0f, 0.0f, 0.0f},
		{1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0xffffffffu, 1.0f, 1.0f, 0.0f, 0.0f},
		{-1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0xffffffffu, 0.0f, 1.0f, 0.0f, 0.0f}
	};
	const std::uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
	const std::vector<W3DLayerVegetationVertex> vegVerts = {
		{{-0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}, {1.0f, 0.0f}, 0xffffffffu},
		{{0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}, {1.0f, 0.0f}, 0xffffffffu},
		{{0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, 0xffffffffu},
		{{-0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}, {1.0f, 0.0f}, 0xffffffffu}
	};

	W3DLayerRenderCache cache(*device);
	W3DLayerTerrainDraw drawer(*device, cache);
	RetailFX::Effect linearVeg = Make_Vegetation_Effect();
	linearVeg.parameters[0] = Make_Sampler2D_Param("BaseSampler", "BaseTexture", 3, 3);
	linearVeg.parameters[0].value.samplerStates.back() = Make_Const_State(171, 2);
	ASSERT_TRUE(drawer.Configure_Vegetation_Effect(linearVeg, &error)) << error;

	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	formats.depth = depthFormat;
	const Viewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, size, size};

	device->Begin_Frame();
	const TransientAllocation vb = device->Allocate_Transient(BufferUsage::Vertex, sizeof(blendVerts));
	const TransientAllocation ib = device->Allocate_Transient(BufferUsage::Index, sizeof(indices));
	ASSERT_TRUE(vb);
	ASSERT_TRUE(ib);
	std::memcpy(vb.cpu, blendVerts, sizeof(blendVerts));
	std::memcpy(ib.cpu, indices, sizeof(indices));

	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = colorTarget;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.depth.texture = depthTarget;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::Store;
	pass.depth.clearDepth = 1.0f;
	pass.label = "terrain state check";
	device->Begin_Pass(pass);
	drawer.Begin(formats, viewport, scissor);

	W3DLayerTerrainRoadCall blendCall;
	blendCall.fvf = 0x252u;
	blendCall.vertexBuffer = vb.buffer;
	blendCall.vertexOffset = vb.offset;
	blendCall.indexBuffer = ib.buffer;
	blendCall.indexOffset = ib.offset;
	blendCall.indexCount = 6;
	Fill_Identity(blendCall.world);
	Fill_Identity(blendCall.view);
	Fill_Identity(blendCall.projection);
	blendCall.baseTexture = tex;
	blendCall.noise1Texture = tex;
	blendCall.noise2Texture = tex;
	Fill_Camera_To_Unit_UV(blendCall.noise1Matrix);
	Fill_Camera_To_Unit_UV(blendCall.noise2Matrix);
	blendCall.isBlend3 = true;
	blendCall.clampBase = true;
	ASSERT_TRUE(drawer.Draw_Road_Or_Blend3_Pass(blendCall, &error)) << error;

	W3DLayerVegetationCall vegCall;
	vegCall.vertices = vegVerts;
	vegCall.indices = indices;
	vegCall.setBinding = [](const RetailFX::Binding &, std::span<RetailFX::Register>, std::span<int>) {};
	vegCall.getTexture = [&](std::string_view) -> TextureId { return tex; };
	vegCall.samplerMaxAnisotropy[0] = 2u;
	ASSERT_TRUE(drawer.Draw_Retail_Vegetation(vegCall, &error)) << error;

	drawer.End();
	device->End_Pass();
	device->End_Frame();
	device->Set_Recorder(nullptr);

	ASSERT_EQ(recorder.draws.size(), 3u);
	EXPECT_EQ(recorder.draws[0].label, "terrain blend3 pass0");
	EXPECT_EQ(recorder.draws[0].sampler0.value, blend3BaseSampler.value);
	EXPECT_EQ(recorder.draws[0].sampler1.value, noiseSampler.value);
	EXPECT_EQ(recorder.draws[1].label, "terrain blend3 pass1");
	EXPECT_EQ(recorder.draws[1].sampler0.value, blend3BaseSampler.value);
	EXPECT_EQ(recorder.draws[1].sampler1.value, noiseSampler.value);
	EXPECT_EQ(recorder.draws[1].destinationAlpha, BlendFactor::SourceColor);
	EXPECT_EQ(recorder.draws[2].label, "terrain retail vegetation");
	EXPECT_EQ(recorder.draws[2].writeMask, ColorWriteRed | ColorWriteGreen | ColorWriteBlue);
	EXPECT_EQ(recorder.draws[2].sampler0.value, vegBaseSampler.value);
	EXPECT_EQ(recorder.draws[2].sampler1.value, blend3BaseSampler.value);

	device->Release_Texture(tex);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
}
}
