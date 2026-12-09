#include "RenderDevice.h"
#include "RenderEffectLayouts.h"
#include "RetailShader/ShaderLibrary.h"
#include "RetailShader/Spirv.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstring>
#include <thread>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;
using namespace RetailShader;

using Pixel = std::array<std::uint8_t, 4>;
constexpr Pixel Diffuse{0, 255, 0, 64};
constexpr Pixel FirstTexture{255, 0, 0, 128};
constexpr Pixel UnintendedTexture{255, 0, 255, 32};
constexpr unsigned Fvf = 0x142;
constexpr unsigned TargetSize = 8;
constexpr unsigned ColorOp = 1;
constexpr unsigned ColorArg1 = 2;
constexpr unsigned ColorArg2 = 3;
constexpr unsigned AlphaOp = 4;
constexpr unsigned AlphaArg1 = 5;
constexpr unsigned AlphaArg2 = 6;

ShaderId Make_Shader(Device &device, Translation &source, ShaderStage stage, std::uint64_t hash, std::string &error)
{
	if (!finishWithSpirv(source, stage == ShaderStage::Pixel, error))
		return {};
	const auto layout = uniformLayout(source.shaderInterface);
	ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = source.spirv.data();
	desc.spirvWords = source.spirv.size();
	desc.entryPoint = source.entry.c_str();
	desc.floatRegisters = layout.floatRegisters;
	desc.intRegisters = layout.intRegisters;
	desc.boolRegisters = layout.boolRegisters;
	desc.textureSlotMask = textureSlotMask(source.shaderInterface);
	desc.sourceHash = hash;
	return device.Create_Shader(desc, &error);
}

UniformBinding Put_Uniforms(Device &device, const Translation &source, const Constants &constants)
{
	const auto data = constants.pack(uniformLayout(source.shaderInterface));
	const auto bytes = static_cast<std::uint32_t>(data.size());
	const auto allocation = device.Allocate_Transient(BufferUsage::Uniform, bytes);
	if (!allocation)
		return {};
	std::memcpy(allocation.cpu, data.data(), bytes);
	return {allocation.buffer, allocation.offset, bytes};
}

void Read_Pixel(Device *device, const FixedDrawState &state, SpirvWriter writer, Pixel &pixel)
{
	std::string error;
	const auto vertexKey = fixedVertexKey(state, true, error);
	ASSERT_TRUE(vertexKey) << error;
	const auto pixelKey = fixedPixelKey(state, error);
	ASSERT_TRUE(pixelKey) << error;
	Options options;
	options.spirvWriter = writer;
	auto vs = fixedVertexShader(*vertexKey, error, options);
	ASSERT_TRUE(vs) << error;
	auto ps = fixedPixelShader(*pixelKey, error, options);
	ASSERT_TRUE(ps) << error;

	PipelineDesc pipeline;
	pipeline.vertexShader = Make_Shader(*device, *vs, ShaderStage::Vertex, fixedKeyHash(*vertexKey), error);
	ASSERT_TRUE(pipeline.vertexShader) << error;
	pipeline.pixelShader = Make_Shader(*device, *ps, ShaderStage::Pixel, fixedKeyHash(*pixelKey), error);
	ASSERT_TRUE(pipeline.pixelShader) << error;
	VertexLayoutDesc layout;
	ASSERT_TRUE(Layout_From_Fvf(Fvf, layout));
	pipeline.vertexLayout = device->Create_Vertex_Layout(layout);
	ASSERT_TRUE(pipeline.vertexLayout);
	pipeline.targets.colorCount = 1;
	pipeline.targets.color[0] = PixelFormat::RGBA8;
	pipeline.depthStencil.depthTest = false;
	pipeline.depthStencil.depthWrite = false;
	pipeline.raster.cull = Render::CullMode::None;
	const auto pipe = device->Create_Pipeline(pipeline, &error);
	ASSERT_TRUE(pipe) << error;

	TextureDesc target;
	target.width = target.height = TargetSize;
	target.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const auto color = device->Create_Texture(target);
	ASSERT_TRUE(color);
	std::array<TextureBinding, 3> textures;
	for (unsigned slot = 0; slot < textures.size(); ++slot)
	{
		const auto texture = device->Create_Texture(TextureDesc{});
		ASSERT_TRUE(texture);
		TextureRegion texel;
		texel.width = texel.height = 1;
		const auto &source = slot == 0 ? FirstTexture : UnintendedTexture;
		device->Upload_Texture(texture, texel, source.data(), source.size(), source.size());
		textures[slot] = {texture, device->Create_Sampler(SamplerDesc{})};
		ASSERT_TRUE(textures[slot].sampler);
	}
	device->Flush_Uploads();

	struct Vertex
	{
		float x, y, z;
		std::uint32_t bgra;
		float u, v;
	};
	constexpr std::uint32_t bgra = 0x4000ff00;
	const std::array<Vertex, 3> triangle{{
		{-1, -1, 0.5f, bgra, 0.5f, 0.5f},
		{3, -1, 0.5f, bgra, 0.5f, 0.5f},
		{-1, 3, 0.5f, bgra, 0.5f, 0.5f}
	}};
	device->Begin_Frame();
	const auto geometry = device->Allocate_Transient(BufferUsage::Vertex, sizeof(triangle));
	ASSERT_TRUE(geometry);
	std::memcpy(geometry.cpu, triangle.data(), sizeof(triangle));
	Constants vertex, fragment;
	ShaderLibrary::fixedConstants(state, false, vertex, fragment);
	const auto vertexUniforms = Put_Uniforms(*device, *vs, vertex);
	const auto pixelUniforms = Put_Uniforms(*device, *ps, fragment);
	ASSERT_TRUE(vertexUniforms.buffer);
	ASSERT_TRUE(pixelUniforms.buffer);
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = color;
	pass.color[0].load = LoadAction::Clear;
	device->Begin_Pass(pass);
	device->Set_Pipeline(pipe);
	device->Set_Viewport({0, 0, TargetSize, TargetSize});
	device->Set_Scissor({0, 0, TargetSize, TargetSize});
	const VertexBufferBinding binding{geometry.buffer, geometry.offset};
	device->Set_Vertex_Buffers(0, &binding, 1);
	device->Set_Uniforms(ShaderStage::Vertex, vertexUniforms);
	device->Set_Uniforms(ShaderStage::Pixel, pixelUniforms);
	ASSERT_TRUE(device->Set_Textures(ShaderStage::Pixel, 0, textures.data(), textures.size()));
	device->Draw({3});
	device->End_Pass();
	TextureRegion region;
	region.x = region.y = TargetSize / 2;
	region.width = region.height = 1;
	const auto readback = device->Read_Texture(color, region);
	device->End_Frame();
	ASSERT_TRUE(readback);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(readback) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	ASSERT_TRUE(device->Readback_Ready(readback));
	EXPECT_TRUE(device->Take_Readback(readback, pixel.data(), pixel.size()));
}

FixedDrawState Draw_State()
{
	FixedDrawState state;
	std::uint32_t stride = 0;
	std::string error;
	state.elements = *fvfElements(Fvf, stride, error);
	for (unsigned i = 0; i < 4; ++i)
		state.world[i][i] = state.view[i][i] = state.projection[i][i] = 1.0f;
	state.render[141] = 1;
	state.render[145] = 1;
	for (auto &stage : state.stage)
	{
		stage[ColorOp] = static_cast<std::uint32_t>(StageOperation::Disable);
		stage[AlphaOp] = static_cast<std::uint32_t>(StageOperation::Disable);
	}
	return state;
}

void Select_Texture(FixedDrawState &state, unsigned slot, bool selectSecond = false)
{
	auto &stage = state.stage[slot];
	const auto op = selectSecond ? StageOperation::SelectArg2 : StageOperation::SelectArg1;
	stage[ColorOp] = stage[AlphaOp] = static_cast<std::uint32_t>(op);
	stage[selectSecond ? ColorArg2 : ColorArg1] = stage[selectSecond ? AlphaArg2 : AlphaArg1] = StageArgument::Texture;
}

class FixedNullTexture : public testing::TestWithParam<SpirvWriter>
{
protected:
	void Compare(FixedDrawState state, const Pixel &expected, const Pixel &withoutNullTracking)
	{
		std::string error;
		auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		ASSERT_TRUE(device) << error;
		if (!device->Caps().shaderPipelines)
			GTEST_SKIP() << "shader pipelines unavailable";
		Pixel actual{}, mutant{};
		ASSERT_NO_FATAL_FAILURE(Read_Pixel(device.get(), state, GetParam(), actual));
		EXPECT_EQ(actual, expected);
		state.unboundTextures = 0;
		ASSERT_NO_FATAL_FAILURE(Read_Pixel(device.get(), state, GetParam(), mutant));
		EXPECT_EQ(mutant, withoutNullTracking);
		EXPECT_NE(mutant, expected);
	}
};

TEST_P(FixedNullTexture, StageZeroCutoffKeepsDiffuse)
{
	auto state = Draw_State();
	Select_Texture(state, 0);
	Select_Texture(state, 1);
	state.unboundTextures = 1u;
	Compare(state, Diffuse, UnintendedTexture);
}

TEST_P(FixedNullTexture, StageOneCutoffKeepsThePreviousStage)
{
	auto state = Draw_State();
	Select_Texture(state, 0);
	Select_Texture(state, 1, true);
	Select_Texture(state, 2);
	state.unboundTextures = 2u;
	Compare(state, FirstTexture, UnintendedTexture);
}

TEST_P(FixedNullTexture, SurvivingAlphaReadUsesOpaqueBlack)
{
	auto state = Draw_State();
	Select_Texture(state, 0);
	state.stage[0][ColorArg1] = StageArgument::Diffuse;
	state.stage[0][ColorArg2] = StageArgument::Texture;
	state.unboundTextures = 1u;
	Pixel opaque = Diffuse;
	opaque[3] = 255;
	Pixel sampled = Diffuse;
	sampled[3] = FirstTexture[3];
	Compare(state, opaque, sampled);
}

INSTANTIATE_TEST_SUITE_P(SpirvWriters, FixedNullTexture, testing::Values(SpirvWriter::Own));

TEST(FixedSpirvWriter, SupportsStageOperationAddInAlphaAndColor)
{
	RetailShader::FixedPixelKey key{};
	key.stages[0].colorOperation = RetailShader::StageOperation::Add;
	key.stages[0].colorArguments = {0, RetailShader::StageArgument::Texture, RetailShader::StageArgument::Diffuse};
	key.stages[0].alphaOperation = RetailShader::StageOperation::Add;
	key.stages[0].alphaArguments = {0, RetailShader::StageArgument::Texture, RetailShader::StageArgument::Diffuse};
	key.stages[0].textureBound = true;
	key.stages[1].colorOperation = RetailShader::StageOperation::Disable;
	std::string error;
	const auto translation = RetailShader::fixedPixelShader(key, error, {.spirvWriter = RetailShader::SpirvWriter::Own});
	ASSERT_TRUE(translation) << error;
	EXPECT_FALSE(translation->spirv.empty());
}

TEST(FixedSpirvWriter, UnsupportedOpRefusesAndLogsOnce)
{
	RetailShader::ShaderLibrary library({}, RetailShader::translateToSpirv, RetailShader::finishWithSpirv);
	std::vector<std::string> reports;
	library.setReport([&reports](const std::string &message) { reports.push_back(message); });
	FixedDrawState state = Draw_State();
	state.stage[0][ColorOp] = static_cast<std::uint32_t>(StageOperation::DotProduct3);
	state.stage[0][ColorArg1] = StageArgument::Texture;
	state.stage[0][ColorArg2] = StageArgument::Diffuse;
	std::string error;
	EXPECT_FALSE(library.fixedFor(state, false, error));
	EXPECT_NE(error.find("fixed function colour operation"), std::string::npos) << error;
	ASSERT_EQ(reports.size(), 1u);
	EXPECT_NE(reports[0].find("own SPIR-V writer refused fixed pixel key"), std::string::npos) << reports[0];
	error.clear();
	EXPECT_FALSE(library.fixedFor(state, false, error));
	EXPECT_EQ(reports.size(), 1u);
}

TEST(FixedSpirvWriter, SupportsPointAndSpotLights)
{
	RetailShader::FixedVertexKey key{};
	key.normal = true;
	key.lighting = true;
	key.lights[0] = RetailShader::LightKind::Point;
	key.lights[1] = RetailShader::LightKind::Spot;
	std::string error;
	const auto translation = RetailShader::fixedVertexShader(key, error, {.spirvWriter = RetailShader::SpirvWriter::Own});
	ASSERT_TRUE(translation) << error;
	EXPECT_FALSE(translation->spirv.empty());
}

TEST(FixedSpirvWriter, SupportsBumpEnvMapAndLuminance)
{
	for (const auto op : {RetailShader::StageOperation::BumpEnvMap, RetailShader::StageOperation::BumpEnvMapLuminance})
	{
		RetailShader::FixedPixelKey key{};
		key.stages[0].colorOperation = op;
		key.stages[0].colorArguments = {0, RetailShader::StageArgument::Texture, RetailShader::StageArgument::Diffuse};
		key.stages[0].alphaOperation = RetailShader::StageOperation::Disable;
		key.stages[0].textureBound = true;
		key.stages[1].colorOperation = RetailShader::StageOperation::Modulate;
		key.stages[1].colorArguments = {0, RetailShader::StageArgument::Texture, RetailShader::StageArgument::Current};
		key.stages[1].alphaOperation = RetailShader::StageOperation::SelectArg1;
		key.stages[1].alphaArguments = {0, RetailShader::StageArgument::Texture, RetailShader::StageArgument::Current};
		key.stages[1].textureBound = true;
		key.stages[2].colorOperation = RetailShader::StageOperation::Disable;
		std::string error;
		const auto translation = RetailShader::fixedPixelShader(key, error, {.spirvWriter = RetailShader::SpirvWriter::Own});
		ASSERT_TRUE(translation) << error;
		EXPECT_FALSE(translation->spirv.empty());
		EXPECT_TRUE(translation->shaderInterface.usesBumpMatrices);
	}
}
}
