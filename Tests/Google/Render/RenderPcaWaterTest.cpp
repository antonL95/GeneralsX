#include "RetailPcaWaterPass.h"
#include "RetailWaterReflectionPass.h"
#include "RetailWaterReflectionScene.h"
#include "Capture.h"
#include "RetailShader/Bytecode.h"
#include "RetailShader/Spirv.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <numeric>
#include <string>
#include <thread>
#include <utility>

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

constexpr unsigned samplerSlot = 5;

std::pair<RetailFX::Program, RetailFX::Program> Pca_Chart_Programs()
{
	using namespace RetailShader;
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
	return {std::move(vertex), std::move(pixel)};
}

TEST(RenderPcaWater, RetainsSurfaceSourcesAndDrawsTheSm3Pass)
{
	using namespace Render;
	using namespace RetailShader;
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	const auto [vertex, pixel] = Pca_Chart_Programs();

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

TEST(RenderPcaWater, SamplesTheCurrentCroppedReflection)
{
	using namespace Render;
	using namespace RetailFX;
	using Vector = std::array<float, 4>;
	using Pixel = std::array<std::uint8_t, 4>;
	constexpr ReflectionCamera camera{
		.cameraToWorld = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 3}}},
		.viewPlane = {-1, -1, 1, 1},
		.nearDistance = 0.25f,
		.farDistance = 10.0f};
	constexpr Vector mirrorBounds{-0.5f, -1, 0.5f, 1};
	constexpr Vector resolveBounds{-1, -1, 0, 1};
	constexpr std::array<Vector, 6> world{{
		{-1.35f, -1.95f, 2, 1}, {-0.9f, 1.95f, 2, 1}, {-0.45f, -1.95f, 2, 1},
		{0.15f, -0.65f, 0, 1}, {0.3f, 0.65f, 0, 1}, {0.45f, -0.65f, 0, 1}}};
	constexpr unsigned sceneSize = 8;
	constexpr unsigned resolvedWidth = 2 * sceneSize;
	constexpr unsigned outputWidth = 6;
	constexpr unsigned outputHeight = 2;
	constexpr const char *sceneVertex = R"(#version 450
layout(std140, set = 0, binding = 0) uniform Vertices { vec4 positions[6]; } vertices;
void main() { gl_Position = vertices.positions[gl_VertexIndex]; }
)";
	constexpr const char *scenePixel = R"(#version 450
layout(std140, set = 0, binding = 1) uniform Tint { vec4 value; } tint;
layout(location = 0) out vec4 colour;
void main() { colour = tint.value; }
)";

	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	const auto createShader = [&](const char *source, ShaderStage stage, unsigned registers) {
		const auto words = RetailShader::spirvFromGlsl(source, stage == ShaderStage::Pixel, error);
		if (!words)
			return ShaderId{};
		ShaderDesc desc;
		desc.stage = stage;
		desc.spirv = words->data();
		desc.spirvWords = words->size();
		desc.floatRegisters = registers;
		return device->Create_Shader(desc, &error);
	};
	PipelineDesc scenePipeline;
	scenePipeline.vertexShader = createShader(sceneVertex, ShaderStage::Vertex, world.size());
	ASSERT_TRUE(scenePipeline.vertexShader) << error;
	scenePipeline.pixelShader = createShader(scenePixel, ShaderStage::Pixel, 1);
	ASSERT_TRUE(scenePipeline.pixelShader) << error;
	scenePipeline.vertexLayout = device->Create_Vertex_Layout({});
	scenePipeline.raster.cull = CullMode::Back;
	scenePipeline.targets.colorCount = 1;
	scenePipeline.targets.color[0] = PixelFormat::BGRA8;

	TextureDesc targetDesc;
	targetDesc.width = outputWidth;
	targetDesc.height = outputHeight;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);
	WaterReflectionFrame reflection;
	PcaWaterSurface surface;
	const auto addProbe = [&](unsigned lane, unsigned sourceX) {
		const float u = (sourceX + 0.5f) / resolvedWidth;
		const float v = 1.5f / sceneSize;
		const auto vertex = [&](float x, float y) {
			return WaterVertex{2 * (x - ViewportPixelCenterShift) / outputWidth - 1,
				1 - 2 * (y - ViewportPixelCenterShift) / outputHeight, 0.5f, {}, {u, v}};
		};
		const float left = 2.0f * lane;
		const auto first = static_cast<std::uint16_t>(surface.vertices.size());
		surface.vertices.push_back(vertex(left, 0));
		surface.vertices.push_back(vertex(left + 2, 0));
		surface.vertices.push_back(vertex(left, outputHeight));
		surface.vertices.push_back(vertex(left + 2, outputHeight));
		for (const auto offset : {0, 1, 2, 1, 3, 2})
			surface.indices.push_back(first + offset);
	};
	addProbe(0, 2);
	addProbe(1, 6);
	addProbe(2, 12);
	RetailShader::PassRecord state;
	RetailShader::SamplerState mirrorSampler;
	mirrorSampler.texture = "WaterReflectionTexture";
	state.samplers.emplace_back(samplerSlot, mirrorSampler);
	state.state.depthTest = false;
	state.state.depthWrite = false;
	TargetFormats targets;
	targets.colorCount = 1;
	targets.color[0] = targetDesc.format;
	const auto [vertex, pixel] = Pca_Chart_Programs();
	RetailPcaWaterPass water(*device);

	RetailWaterReflectionScene scene(*device);
	RetailWaterReflectionPass resolve(*device);
	constexpr Pixel white{255, 255, 255, 255};
	constexpr std::array<Vector, 2> tints{{{1, 0, 0, 1}, {0, 1, 0, 1}}};
	constexpr std::array<Pixel, 2> expected{{{0, 0, 255, 255}, {0, 255, 0, 255}}};
	for (std::size_t frame = 0; frame < tints.size(); ++frame)
	{
		SCOPED_TRACE(frame);
		device->Begin_Frame();
		reflection.Begin();
		EXPECT_FALSE(Bind_Pca_Water_Textures(surface, state, reflection.For_Plane(1.0f), {}));
		const TextureId sceneColor = scene.Draw(camera, 1, mirrorBounds, FrontFace::CounterClockwise, sceneSize, sceneSize,
			[&](const ReflectedSceneView &view, PixelFormat depthFormat) {
				scenePipeline.raster.frontFace = view.frontFace;
				scenePipeline.targets.depth = depthFormat;
				const auto pipeline = device->Create_Pipeline(scenePipeline, &error);
				std::array<Vector, world.size()> clip{};
				for (std::size_t i = 0; i < world.size(); ++i)
				{
					Vector point{0, 0, 0, 1};
					for (std::size_t row = 0; row < view.worldToCamera.size(); ++row)
						point[row] = std::inner_product(view.worldToCamera[row].begin(), view.worldToCamera[row].end(),
							world[i].begin(), 0.0f);
					for (std::size_t row = 0; row < view.projection.size(); ++row)
						clip[i][row] = std::inner_product(view.projection[row].begin(), view.projection[row].end(), point.begin(), 0.0f);
				}
				const auto positions = device->Allocate_Transient(BufferUsage::Uniform, sizeof(clip));
				const auto tint = device->Allocate_Transient(BufferUsage::Uniform, sizeof(Vector));
				if (!pipeline || !positions || !tint)
					return false;
				std::memcpy(positions.cpu, clip.data(), sizeof(clip));
				std::memcpy(tint.cpu, tints[frame].data(), sizeof(Vector));
				device->Set_Pipeline(pipeline);
				device->Set_Uniforms(ShaderStage::Vertex, {positions.buffer, positions.offset, sizeof(clip)});
				device->Set_Uniforms(ShaderStage::Pixel, {tint.buffer, tint.offset, sizeof(Vector)});
				device->Draw({world.size()});
				return true;
			});
		bool drawn = false;
		if (sceneColor)
			reflection.Set(1, resolve.Draw(sceneColor, resolvedWidth, sceneSize, resolveBounds, error));
		if (Bind_Pca_Water_Textures(surface, state, reflection.For_Plane(1), {}))
		{
			if (frame == 0)
				EXPECT_TRUE(water.Setup(vertex, pixel, state, surface, targets, false, error)) << error;
			PassDesc pass;
			pass.colorCount = 1;
			pass.color[0].texture = target;
			pass.color[0].load = LoadAction::Clear;
			device->Begin_Pass(pass);
			device->Set_Viewport({0, 0, outputWidth, outputHeight, 0, 1});
			drawn = water.Draw(surface, [](const auto &, auto values, auto) {
				if (!values.empty())
					values[0] = {1, 1, 1, 1};
			});
			device->End_Pass();
		}
		device->End_Frame();
		ASSERT_TRUE(drawn) << error;
		EXPECT_EQ(device->Last_Frame_Stats().draws, 3u);
		const auto read = device->Read_Texture(target, {.y = 1, .width = outputWidth, .height = 1});
		ASSERT_TRUE(read);
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!device->Readback_Ready(read))
		{
			ASSERT_LT(std::chrono::steady_clock::now(), deadline);
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		std::array<Pixel, outputWidth> actual{};
		ASSERT_TRUE(device->Take_Readback(read, actual.data(), sizeof(actual)));
		EXPECT_EQ(actual, (std::array<Pixel, outputWidth>{expected[frame], expected[frame], white, white, white, white}));
	}
	device->Begin_Frame();
	reflection.Begin();
	const auto refused = scene.Draw(camera, 1, mirrorBounds, FrontFace::CounterClockwise, sceneSize, sceneSize,
		[](const ReflectedSceneView &, PixelFormat) { return false; });
	reflection.Set(1, refused);
	EXPECT_FALSE(Bind_Pca_Water_Textures(surface, state, reflection.For_Plane(1), {}));
	EXPECT_TRUE(surface.textures.empty());
	device->End_Frame();
	EXPECT_EQ(device->Last_Frame_Stats().draws, 0u);
	device->Release_Texture(target);
}

TEST(RenderPcaWater, DrawsAnAuthoredPcaCapture)
{
	using namespace Render;
	std::string path;
	if (const char *envPath = std::getenv("GENERALSX_TEST_PCA_CAPTURE"); envPath && std::filesystem::is_regular_file(envPath))
		path = envPath;
	else
	{
		for (const char *candidate : {
			"/app/game/analysis/pca-water/WaterShader_PCA_U.capture",
			"game/analysis/pca-water/WaterShader_PCA_U.capture"})
		{
			if (std::filesystem::is_regular_file(candidate))
			{
				path = candidate;
				break;
			}
		}
	}
	if (path.empty())
		GTEST_SKIP() << "Set GENERALSX_TEST_PCA_CAPTURE to an existing authored standing-water capture";

	std::string error;
	const auto capture = ShaderTrial::readCapture(path, error);
	ASSERT_TRUE(capture) << error;
	ASSERT_TRUE(capture->label.starts_with("WaterShader:PCA_U")) << capture->label;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	RetailFX::Program vertex;
	vertex.tokens = capture->vs;
	vertex.bindings.push_back({"captured vertex floats", 2, 0, static_cast<unsigned>(capture->vsFloats.size()), {}});
	vertex.bindings.push_back({"captured vertex booleans", 0, 0, static_cast<unsigned>(capture->vsBooleans.size()), {}});
	RetailFX::Program pixel;
	pixel.tokens = capture->ps;
	pixel.bindings.push_back({"captured pixel floats", 2, 0, static_cast<unsigned>(capture->psFloats.size()), {}});
	const RetailFX::SetBinding setBinding = [&](const auto &binding, auto values, auto booleans) {
		if (binding.name == "captured vertex floats")
			std::copy(capture->vsFloats.begin(), capture->vsFloats.end(), values.begin());
		else if (binding.name == "captured pixel floats")
			std::copy(capture->psFloats.begin(), capture->psFloats.end(), values.begin());
		else if (binding.name == "captured vertex booleans")
			std::copy(capture->vsBooleans.begin(), capture->vsBooleans.end(), booleans.begin());
	};

	RetailFX::PcaWaterSurface surface;
	for (const auto &v : capture->vertices)
		surface.vertices.push_back({v.position[0], v.position[1], v.position[2],
			{v.normal[0], v.normal[1], v.normal[2]}, {v.uv[0], v.uv[1]}, {v.uv1[0], v.uv1[1]}});
	for (const auto i : capture->indices)
	{
		ASSERT_LE(i, std::numeric_limits<std::uint16_t>::max());
		surface.indices.push_back(static_cast<std::uint16_t>(i));
	}

	RetailShader::PassRecord state;
	state.state.depthTest = false;
	state.state.depthWrite = false;
	state.state.blend = capture->alphaBlend != 0;
	ASSERT_EQ(capture->srcBlend, 5u);
	ASSERT_EQ(capture->dstBlend, 6u);
	state.state.sourceColor = RetailShader::BlendFactor::SourceAlpha;
	state.state.destinationColor = RetailShader::BlendFactor::InverseSourceAlpha;
	unsigned binds = 0;
	for (const auto &sampler : capture->samplers)
	{
		ASSERT_FALSE(sampler.substituted) << sampler.slot;
		ASSERT_FALSE(sampler.image.volume) << sampler.slot;
		const auto &image = sampler.image;
		TextureDesc desc;
		desc.width = image.width;
		desc.height = image.height;
		desc.format = PixelFormat::RGBA8;
		const TextureId texture = device->Create_Texture(desc);
		ASSERT_TRUE(texture) << sampler.slot;
		device->Upload_Texture(texture, {.width = desc.width, .height = desc.height}, image.rgba.data(), desc.width * 4, 0);
		surface.textures.push_back({sampler.slot, TextureKind::Texture2D, [texture, &binds] {
			++binds;
			return texture;
		}});
		std::vector<RetailShader::StateInput> samplerInputs;
		for (const auto &[operation, value] : sampler.states)
			samplerInputs.push_back({.operation = operation + 164, .words = {value}});
		std::vector<RetailShader::StateNote> notes;
		std::vector<RetailShader::DeferredState> deferred;
		auto decoded = RetailShader::decodeSampler(samplerInputs, notes, deferred);
		ASSERT_TRUE(deferred.empty());
		state.samplers.emplace_back(sampler.slot, std::move(decoded));
	}
	ASSERT_FALSE(surface.textures.empty());

	TextureDesc targetDesc;
	targetDesc.width = capture->viewportWidth;
	targetDesc.height = capture->viewportHeight;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.usage = TextureUsage::ColorTarget;
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);
	TargetFormats targets;
	targets.colorCount = 1;
	targets.color[0] = targetDesc.format;
	RetailFX::RetailPcaWaterPass water(*device);
	ASSERT_TRUE(water.Setup(vertex, pixel, state, surface, targets, false, error)) << error;

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device->Begin_Pass(pass);
	device->Set_Viewport({0.0f, 0.0f, float(targetDesc.width), float(targetDesc.height), 0.0f, 1.0f});
	const bool drawn = water.Draw(surface, setBinding);
	device->End_Pass();
	device->End_Frame();
	EXPECT_TRUE(drawn);
	EXPECT_EQ(device->Last_Frame_Stats().draws, 1u);
	EXPECT_EQ(binds, capture->samplers.size());
}

TEST(RenderPcaWater, StandingWaterSm2AndWorldWriteMaskMatchLegacy)
{
	using namespace Render;
	using namespace RetailShader;
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr unsigned sampler2DDeclaration = 0x90000000u;
	RetailFX::Program vertex;
	vertex.tokens = {
		0xfffe0200,
		Op(OpDcl, 2), 0x80000000u | UsagePosition, Destination(RegInput, 0),
		Op(OpDcl, 2), 0x80000000u | UsageNormal, Destination(RegInput, 1),
		Op(OpMov, 2), Destination(RegRasterOut, 0), Source(RegInput, 0),
		Op(OpMov, 2), Destination(RegTexcoordOut, 0), Source(RegInput, 1),
		0x0000ffff,
	};
	RetailFX::Program pixel;
	pixel.tokens = {
		0xffff0200,
		Op(OpDcl, 2), 0x80000000u, Destination(RegTexture, 0),
		Op(OpDcl, 2), sampler2DDeclaration, Destination(RegSampler, 0),
		Op(OpTex, 3), Destination(RegTemp, 0), Source(RegTexture, 0), Source(RegSampler, 0),
		Op(OpMov, 2), Destination(RegColorOut, 0), Source(RegTemp, 0),
		0x0000ffff,
	};

	TextureDesc sourceDesc;
	sourceDesc.format = PixelFormat::BGRA8;
	const TextureId source = device->Create_Texture(sourceDesc);
	ASSERT_TRUE(source);
	const std::array<std::uint8_t, 4> texel{64, 128, 192, 255};
	device->Upload_Texture(source, {.width = 1, .height = 1}, texel.data(), texel.size(), 0);

	RetailFX::PcaWaterSurface surface;
	surface.vertices = {{-1, -1, 0.5f, {}}, {3, -1, 0.5f, {}}, {-1, 3, 0.5f, {}}};
	surface.indices = {0, 1, 2};
	surface.textures.push_back({0u, Render::TextureKind::Texture2D, [&] { return source; }});

	PassRecord state;
	state.state.depthTest = true;
	state.state.depthWrite = true;
	state.state.blend = true;
	state.state.sourceColor = RetailShader::BlendFactor::SourceAlpha;
	state.state.destinationColor = RetailShader::BlendFactor::InverseSourceAlpha;
	TargetFormats targets;
	targets.colorCount = 1;
	targets.color[0] = PixelFormat::BGRA8;
	targets.depth = device->Caps().depth24Stencil8 ? PixelFormat::Depth24Stencil8 : PixelFormat::Depth32FloatStencil8;

	RetailFX::RetailPcaWaterPass water(*device);
	ASSERT_TRUE(water.Setup(vertex, pixel, state, surface, targets, false, error)) << error;

	struct Recorder final : DrawRecorder
	{
		std::uint8_t writeMask = 0;
		void Frame(std::uint32_t) override {}
		void Record(const DrawRecord &record) override
		{
			if (record.pipelineDesc)
				writeMask = record.pipelineDesc->blend[0].writeMask;
		}
		void Name_Texture(TextureId, const char *) override {}
	} recorder;
	device->Set_Recorder(&recorder);

	TextureDesc colorDesc = sourceDesc;
	colorDesc.width = colorDesc.height = 4;
	colorDesc.usage = TextureUsage::ColorTarget;
	const TextureId colorTarget = device->Create_Texture(colorDesc);
	TextureDesc depthDesc;
	depthDesc.width = depthDesc.height = 4;
	depthDesc.format = targets.depth;
	depthDesc.usage = TextureUsage::DepthTarget;
	const TextureId depthTarget = device->Create_Texture(depthDesc);
	ASSERT_TRUE(colorTarget && depthTarget);

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = colorTarget;
	pass.color[0].load = LoadAction::Clear;
	pass.depth.texture = depthTarget;
	pass.depth.depthLoad = LoadAction::Clear;
	device->Begin_Pass(pass);
	device->Set_Viewport({0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 1.0f});
	ASSERT_TRUE(water.Draw(surface, [](const auto &, auto, auto) {}));
	device->End_Pass();
	device->End_Frame();
	device->Set_Recorder(nullptr);

	EXPECT_EQ(recorder.writeMask, ColorWriteRed | ColorWriteGreen | ColorWriteBlue);
	device->Release_Texture(depthTarget);
	device->Release_Texture(colorTarget);
	device->Release_Texture(source);
}

}
