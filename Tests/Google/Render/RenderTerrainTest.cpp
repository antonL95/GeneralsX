#include "W3DDevice/GameClient/W3DLayerTerrainDraw.h"

#include "RenderDevice.h"
#include "RenderHeldArrays.h"
#include "RenderTextureConvert.h"
#include "retailfx.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;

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
	W3DLayerTerrainDraw drawer(*device);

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

	W3DLayerTerrainDraw drawer(*device);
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

	W3DLayerTerrainDraw drawer(*device);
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
}
