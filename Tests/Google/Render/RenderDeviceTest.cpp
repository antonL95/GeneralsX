#include "RenderDevice.h"
#include "RenderSkinGeometry.h"
#include "RenderStaticMeshes.h"
#include "RenderStateSnapshot.h"
#include "RetailPass.h"
#include "RetailShader/HandWritten.h"
#include "RetailShader/Spirv.h"
#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <thread>
#include <vector>
#include <functional>

namespace RetailShader
{
std::optional<std::vector<uint32_t>> spirvComputeFromGlsl(const std::string &glsl, std::string &error);
}

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#define RENDER_TEST_BACKEND_NAME "metal"
#endif

namespace
{
using namespace Render;

constexpr Backend TestedBackend = Backend::RENDER_TEST_BACKEND;
constexpr Backend OtherBackend = TestedBackend == Backend::Metal ? Backend::Vulkan : Backend::Metal;

std::unique_ptr<Device> Make_Device()
{
	std::string error;
	auto device = Create_Offscreen_Device(TestedBackend, &error);
	EXPECT_TRUE(device) << error;
	return device;
}

bool Wait(Device &device, ReadbackId readback)
{
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(readback))
	{
		if (std::chrono::steady_clock::now() > end)
			return false;
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	return true;
}

std::vector<std::uint8_t> Read(Device &device, TextureId texture, const TextureRegion &region, std::uint32_t rowBytes,
	std::uint32_t rows)
{
	const ReadbackId readback = device.Read_Texture(texture, region);
	EXPECT_TRUE(readback);
	if (!readback)
		return {};
	EXPECT_TRUE(Wait(device, readback));
	std::vector<std::uint8_t> pixels(std::size_t(rowBytes) * rows);
	EXPECT_TRUE(device.Take_Readback(readback, pixels.data(), rowBytes));
	return pixels;
}

TextureId Color_Target(Device &device, PixelFormat format, std::uint32_t width, std::uint32_t height)
{
	TextureDesc desc;
	desc.format = format;
	desc.width = width;
	desc.height = height;
	desc.usage = TextureUsage::Sampled | TextureUsage::ColorTarget | TextureUsage::CopySource |
		TextureUsage::CopyDestination;
	return device.Create_Texture(desc);
}

void Clear_Pass(Device &device, TextureId target, float r, float g, float b, float a)
{
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[0] = r;
	pass.color[0].clearColor[1] = g;
	pass.color[0].clearColor[2] = b;
	pass.color[0].clearColor[3] = a;
	device.Begin_Pass(pass);
	device.End_Pass();
}

void Expect_Pixel(const std::vector<std::uint8_t> &pixels, std::size_t index, int b, int g, int r, int a)
{
	ASSERT_GE(pixels.size(), index * 4 + 4);
	EXPECT_NEAR(pixels[index * 4 + 0], b, 1) << "pixel " << index;
	EXPECT_NEAR(pixels[index * 4 + 1], g, 1) << "pixel " << index;
	EXPECT_NEAR(pixels[index * 4 + 2], r, 1) << "pixel " << index;
	EXPECT_NEAR(pixels[index * 4 + 3], a, 1) << "pixel " << index;
}

struct TestVertex
{
	float x, y, z;
	float r, g, b, a;
};

ShaderId Test_Shader(Device &device, const char *glsl, ShaderStage stage, std::string &error)
{
	const auto words = RetailShader::spirvFromGlsl(glsl, stage == ShaderStage::Pixel, error);
	if (!words)
		return {};
	ShaderDesc shader;
	shader.stage = stage;
	shader.spirv = words->data();
	shader.spirvWords = words->size();
	return device.Create_Shader(shader, &error);
}

PipelineDesc Test_Draw_Desc(Device &device, PixelFormat format, const char *fragment, std::string &error)
{
	constexpr const char *vertex = R"(#version 450
layout(location=0) in vec3 position;
layout(location=1) in vec4 color;
layout(location=0) out vec4 payload;
void main() { gl_Position = vec4(position, 1.0); payload = color; }
)";
	PipelineDesc desc;
	desc.vertexShader = Test_Shader(device, vertex, ShaderStage::Vertex, error);
	if (!desc.vertexShader)
		return desc;
	desc.pixelShader = Test_Shader(device, fragment, ShaderStage::Pixel, error);
	if (!desc.pixelShader)
		return desc;
	VertexLayoutDesc layout;
	layout.attributes[0] = {0, 0, 0, AttributeFormat::Float3};
	layout.attributes[1] = {1, 0, 12, AttributeFormat::Float4};
	layout.attributeCount = 2;
	layout.streams[0].stride = sizeof(TestVertex);
	layout.streamCount = 1;
	desc.vertexLayout = device.Create_Vertex_Layout(layout);
	desc.targets.colorCount = 1;
	desc.targets.color[0] = format;
	desc.raster.cull = CullMode::None;
	desc.depthStencil.depthTest = false;
	desc.depthStencil.depthWrite = false;
	return desc;
}

std::vector<std::uint8_t> Draw_Storage_Test(Device &device, const char *vertex, std::uint32_t slot,
	std::span<const float> data, std::uint32_t count, std::uint32_t firstInstance,
	const std::function<void(const StorageBinding &)> &beforeDraw = {})
{
	constexpr const char *pixel = R"(#version 450
layout(location=0) in vec4 color;
layout(location=0) out vec4 target;
void main() { target = color; }
)";
	std::string error;
	PipelineDesc desc;
	desc.vertexShader = Test_Shader(device, vertex, ShaderStage::Vertex, error);
	desc.pixelShader = Test_Shader(device, pixel, ShaderStage::Pixel, error);
	desc.targets.colorCount = 1;
	desc.targets.color[0] = PixelFormat::BGRA8;
	desc.raster.cull = CullMode::None;
	desc.depthStencil.depthTest = desc.depthStencil.depthWrite = false;
	const auto pipeline = device.Create_Pipeline(desc, &error);
	EXPECT_TRUE(pipeline) << error;
	if (!pipeline)
		return {};

	const auto target = Color_Target(device, PixelFormat::BGRA8, 8, 8);
	device.Begin_Frame();
	const auto alignment = device.Caps().storageAlignment;
	const auto upload = device.Allocate_Transient(BufferUsage::Storage, alignment + data.size_bytes());
	EXPECT_TRUE(upload);
	if (!upload)
		return {};
	std::memset(upload.cpu, 0, alignment);
	std::memcpy(static_cast<std::byte *>(upload.cpu) + alignment, data.data(), data.size_bytes());
	const StorageBinding binding{upload.buffer, upload.offset + alignment, static_cast<std::uint32_t>(data.size_bytes())};
	if (beforeDraw)
		beforeDraw(binding);
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device.Begin_Pass(pass);
	device.Set_Pipeline(pipeline);
	device.Set_Viewport({0, 0, 8, 8});
	device.Set_Scissor({0, 0, 8, 8});
	device.Set_Storage(ShaderStage::Vertex, slot, binding);
	device.Draw({6, 0, count, firstInstance});
	device.End_Pass();
	TextureRegion region;
	region.width = region.height = 8;
	const auto readback = device.Read_Texture(target, region);
	device.End_Frame();
	EXPECT_TRUE(readback);
	EXPECT_TRUE(Wait(device, readback));
	std::vector<std::uint8_t> pixels(8 * 8 * 4);
	EXPECT_TRUE(device.Take_Readback(readback, pixels.data(), 8 * 4));
	return pixels;
}

TEST(RenderDevice, StorageBufferFeedsTheVertexShader)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	constexpr const char *vertex = R"(#version 450
layout(std430,set=0,binding=36) readonly buffer Palettes { mat4 transform; } palettes;
layout(location=0) out vec4 color;
const vec2 corners[6] = vec2[6](vec2(-1,-1),vec2(0,-1),vec2(-1,1),vec2(-1,1),vec2(0,-1),vec2(0,1));
void main() { gl_Position = palettes.transform * vec4(corners[gl_VertexIndex], 0, 1); color = vec4(1,0,0,1); }
)";
	const std::array<float, 16> translation{1,0,0,0, 0,1,0,0, 0,0,1,0, 1,0,0,1};
	const auto pixels = Draw_Storage_Test(*device, vertex, PaletteStorageSlot, translation, 1, 0);
	Expect_Pixel(pixels, 4 * 8 + 1, 0, 0, 0, 0);
	Expect_Pixel(pixels, 4 * 8 + 6, 0, 0, 255, 255);
}

TEST(RenderDevice, ComputeWritesAreSeenByTheNextDraw)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	constexpr const char *compute = R"(#version 450
layout(local_size_x=64) in;
layout(std140,set=0,binding=0) uniform Step { vec4 delta; } step;
layout(std430,set=0,binding=1) buffer Records { vec4 value; } records;
void main() { if (gl_GlobalInvocationID.x == 0) records.value += step.delta; }
)";
	constexpr const char *vertex = R"(#version 450
layout(std430,set=0,binding=37) readonly buffer Records { vec4 value; } records;
layout(location=0) out vec4 color;
const vec2 corners[6] = vec2[6](vec2(-1,-1),vec2(1,-1),vec2(-1,1),vec2(-1,1),vec2(1,-1),vec2(1,1));
void main() { gl_Position = vec4(corners[gl_VertexIndex], 0, 1); color = records.value; }
)";
	std::string error;
	const auto words = RetailShader::spirvComputeFromGlsl(compute, error);
	ASSERT_TRUE(words) << error;
	ShaderDesc shader;
	shader.stage = ShaderStage::Compute;
	shader.spirv = words->data();
	shader.spirvWords = words->size();
	const auto id = device->Create_Shader(shader, &error);
	ASSERT_TRUE(id) << error;
	const auto pipeline = device->Create_Compute_Pipeline(id, &error);
	ASSERT_TRUE(pipeline) << error;
	device->Release_Shader(id);
	const std::array<float, 4> initial{0, 0, 0, 1}, delta{0.5f, 0, 0, 0};
	const auto pixels = Draw_Storage_Test(*device, vertex, InstanceStorageSlot, initial, 1, 0,
		[&](const StorageBinding &binding) {
			const auto uniform = device->Allocate_Transient(BufferUsage::Uniform, sizeof(delta));
			ASSERT_TRUE(uniform);
			std::memcpy(uniform.cpu, delta.data(), sizeof(delta));
			const UniformBinding step{uniform.buffer, uniform.offset, sizeof(delta)};
			device->Dispatch(pipeline, std::span(&binding, 1), step, 1);
			device->Dispatch(pipeline, std::span(&binding, 1), step, 1);
		});
	Expect_Pixel(pixels, 4 * 8 + 4, 0, 0, 255, 255);
}

TEST(RenderDevice, FirstInstanceReachesTheInstanceIndex)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	constexpr const char *vertex = R"(#version 450
layout(std430,set=0,binding=37) readonly buffer Instances { vec4 records[]; } instances;
layout(location=0) out vec4 color;
const vec2 corners[6] = vec2[6](vec2(-1,-1),vec2(0,-1),vec2(-1,1),vec2(-1,1),vec2(0,-1),vec2(0,1));
void main() {
	vec4 record = instances.records[gl_InstanceIndex];
	gl_Position = vec4(corners[gl_VertexIndex] + vec2(record.w, 0), 0, 1);
	color = vec4(record.xyz, 1);
}
)";
	const std::array<float, 20> records{0,0,1,0, 0,0,1,1, 0,0,1,0, 1,0,0,0, 0,1,0,1};
	const auto pixels = Draw_Storage_Test(*device, vertex, InstanceStorageSlot, records, 2, 3);
	Expect_Pixel(pixels, 4 * 8 + 1, 0, 0, 255, 255);
	Expect_Pixel(pixels, 4 * 8 + 6, 0, 255, 0, 255);
}

TEST(RenderDevice, SkinnedCasterDepthMatchesTheProjectedCaster)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	using namespace RetailShadowLayer;
	constexpr unsigned size = 32;
	constexpr const char *cpuVertex = R"(#version 450
layout(location=0) in vec3 position;
layout(location=0) out vec4 payload;
void main() { gl_Position = vec4(position, 1); payload = vec4(position.z, 0, 0, 1); }
)";
	constexpr const char *depthPixel = R"(#version 450
layout(location=0) in vec4 payload;
layout(location=0) out float depth;
void main() { depth = payload.x; }
)";
	std::string error;
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto translated = RetailShader::shadowCasterVertex(true, false, error, options);
	ASSERT_TRUE(translated) << error;
	ShaderDesc shader;
	shader.stage = ShaderStage::Vertex;
	shader.spirv = translated->spirv.data();
	shader.spirvWords = translated->spirv.size();
	const auto gpuVertex = device->Create_Shader(shader, &error);
	ASSERT_TRUE(gpuVertex) << error;

	TargetFormats formats;
	formats.color[0] = PixelFormat::R32Float;
	formats.colorCount = 1;
	formats.depth = device->Caps().depth24Stencil8 ? PixelFormat::Depth24Stencil8 : PixelFormat::Depth32FloatStencil8;
	auto desc = Shadow_Caster_Pipeline(formats, TerrainShadowMapMode::Opaque);
	desc.pixelShader = Test_Shader(*device, depthPixel, ShaderStage::Pixel, error);
	ASSERT_TRUE(desc.pixelShader) << error;
	desc.vertexShader = gpuVertex;
	desc.vertexLayout = device->Create_Vertex_Layout(Static_Shadow_Caster_Layout(true, false));
	const auto gpu = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(gpu) << error;
	desc.vertexShader = Test_Shader(*device, cpuVertex, ShaderStage::Vertex, error);
	desc.vertexLayout = device->Create_Vertex_Layout(Static_Shadow_Caster_Layout(false, false));
	const auto cpu = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(cpu) << error;

	const std::array<StaticMeshVertex, 4> vertices{{
		{{0.18f, 0.20f, 0.22f}, {}}, {{0.62f, 0.19f, 0.32f}, {}},
		{{0.19f, 0.73f, 0.35f}, {}}, {{0.59f, 0.68f, 0.45f}, {}}
	}};
	const std::array<std::uint16_t, 6> indices{0, 1, 2, 1, 3, 2};
	constexpr std::array<float, 3> shift{0.12f, -0.09f, 0.17f};
	const std::array<float, 24> bones{1,0,0,0, 0,1,0,0, 0,0,1,0,
		1,0,0,shift[0], 0,1,0,shift[1], 0,0,1,shift[2]};
	const std::array<float, 4> blend{0, 0.40f, 0, 1};
	std::array<SkinVertex, 4> skins{};
	auto projected = vertices;
	for (std::size_t i = 0; i < vertices.size(); ++i)
	{
		skins[i].bones[1] = 1;
		skins[i].weights[0] = 1 - blend[i];
		skins[i].weights[1] = blend[i];
		for (unsigned axis = 0; axis < 3; ++axis)
		{
			skins[i].position1[axis] = vertices[i].position[axis];
			projected[i].position[axis] += shift[axis] * blend[i];
		}
		projected[i].position[0] = (projected[i].position[0] * size - 0.5f) * (2.0f / size) - 1.0f;
		projected[i].position[1] = 1.0f - (projected[i].position[1] * size - 0.5f) * (2.0f / size);
	}
	const ShadowProjection projection{{{1,0,0,0}, {0,1,0,0}, {0,0,1,0}}, {1.0f / size}};
	const ShadowInstance instance{0, 1, {}};
	TextureDesc depthDesc;
	depthDesc.width = depthDesc.height = size;
	depthDesc.format = formats.depth;
	depthDesc.usage = TextureUsage::DepthTarget;
	const auto depth = device->Create_Texture(depthDesc);
	const auto target = Color_Target(*device, PixelFormat::R32Float, size, size);
	ASSERT_TRUE(depth);
	ASSERT_TRUE(target);

	device->Begin_Frame();
	const auto upload = [&](BufferUsage usage, const auto &data) {
		const auto result = device->Allocate_Transient(usage, sizeof(data));
		EXPECT_TRUE(result);
		if (result)
			std::memcpy(result.cpu, &data, sizeof(data));
		return result;
	};
	const auto vb = upload(BufferUsage::Vertex, vertices);
	const auto sk = upload(BufferUsage::Vertex, skins);
	const auto reference = upload(BufferUsage::Vertex, projected);
	const auto ib = upload(BufferUsage::Index, indices);
	const auto uniforms = upload(BufferUsage::Uniform, projection);
	const auto records = upload(BufferUsage::Storage, instance);
	const auto palettes = upload(BufferUsage::Storage, bones);

	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[0] = 1;
	pass.depth.texture = depth;
	pass.depth.depthLoad = LoadAction::Clear;
	TextureRegion region;
	region.width = region.height = size;
	const auto draw = [&](bool useGpu) {
		device->Begin_Pass(pass);
		device->Set_Pipeline(useGpu ? gpu : cpu);
		device->Set_Viewport({0, 0, float(size), float(size)});
		const VertexBufferBinding streams[]{{vb.buffer, vb.offset}, {sk.buffer, sk.offset}};
		const VertexBufferBinding oracle{reference.buffer, reference.offset};
		device->Set_Vertex_Buffers(0, useGpu ? streams : &oracle, useGpu ? 2 : 1);
		if (useGpu)
		{
			device->Set_Uniforms(ShaderStage::Vertex, {uniforms.buffer, uniforms.offset, sizeof(projection)});
			device->Set_Storage(ShaderStage::Vertex, PaletteStorageSlot, {palettes.buffer, palettes.offset, sizeof(bones)});
			device->Set_Storage(ShaderStage::Vertex, InstanceStorageSlot, {records.buffer, records.offset, sizeof(instance)});
		}
		device->Set_Index_Buffer(ib.buffer, ib.offset, IndexFormat::UInt16);
		EXPECT_TRUE(device->Try_Draw_Indexed({static_cast<std::uint32_t>(indices.size())}));
		device->End_Pass();
		return device->Read_Texture(target, region);
	};
	const auto expectedRead = draw(false);
	const auto actualRead = draw(true);
	device->End_Frame();
	ASSERT_TRUE(Wait(*device, expectedRead));
	ASSERT_TRUE(Wait(*device, actualRead));
	std::array<float, size * size> expected, actual;
	ASSERT_TRUE(device->Take_Readback(expectedRead, expected.data(), size * sizeof(float)));
	ASSERT_TRUE(device->Take_Readback(actualRead, actual.data(), size * sizeof(float)));

	unsigned commonPixels = 0;
	for (unsigned y = 0; y < size; ++y)
		for (unsigned x = 0; x < size; ++x)
		{
			const unsigned i = y * size + x;
			if (expected[i] < 1 && actual[i] < 1)
			{
				++commonPixels;
				EXPECT_NEAR(actual[i], expected[i], 1e-4);
			}
			else if (expected[i] != actual[i])
			{
				const auto &other = expected[i] == 1 ? expected : actual;
				bool touches = false;
				for (unsigned row = y > 0 ? y - 1 : 0; row <= std::min(y + 1, size - 1); ++row)
					for (unsigned col = x > 0 ? x - 1 : 0; col <= std::min(x + 1, size - 1); ++col)
						touches |= other[row * size + col] < 1;
				EXPECT_TRUE(touches) << x << "," << y;
			}
		}
	EXPECT_GT(commonPixels, 100u);
}

void Draw_Test_Vertices(Device &device, PipelineId pipeline, std::span<const TestVertex> vertices)
{
	const auto allocation = device.Allocate_Transient(BufferUsage::Vertex, static_cast<std::uint32_t>(vertices.size_bytes()));
	ASSERT_TRUE(allocation);
	std::memcpy(allocation.cpu, vertices.data(), vertices.size_bytes());
	const VertexBufferBinding binding{allocation.buffer, allocation.offset};
	device.Set_Pipeline(pipeline);
	device.Set_Viewport({0, 0, 8, 8});
	device.Set_Scissor({0, 0, 8, 8});
	device.Set_Vertex_Buffers(0, &binding, 1);
	device.Draw({static_cast<std::uint32_t>(vertices.size())});
}

TEST(RenderDevice, MetalIsAvailable)
{
	EXPECT_TRUE(Backend_Available(TestedBackend));
	EXPECT_FALSE(Backend_Available(OtherBackend));
	auto device = Make_Device();
	ASSERT_TRUE(device);
	EXPECT_EQ(device->Caps().backendName, RENDER_TEST_BACKEND_NAME);
	EXPECT_TRUE(device->Caps().depth32FloatStencil8);
	EXPECT_EQ(device->Caps().uniformAlignment, 256u);
	EXPECT_EQ(device->Caps().sampleCountMask & 1u, 1u);
	EXPECT_EQ(device->Caps().sampleCountMask & 4u, 4u);
}

TEST(RenderDevice, ClearsAndReadsBack)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId target = Color_Target(*device, PixelFormat::BGRA8, 8, 4);
	ASSERT_TRUE(target);
	device->Begin_Frame();
	Clear_Pass(*device, target, 0.25f, 0.5f, 0.75f, 1.0f);
	TextureRegion region;
	region.width = 8;
	region.height = 4;
	const ReadbackId readback = device->Read_Texture(target, region);
	ASSERT_TRUE(readback);
	EXPECT_FALSE(device->Readback_Ready(readback));
	device->End_Frame();
	ASSERT_TRUE(Wait(*device, readback));
	std::vector<std::uint8_t> pixels(8 * 4 * 4);
	ASSERT_TRUE(device->Take_Readback(readback, pixels.data(), 8 * 4));
	for (std::size_t i = 0; i < 32; ++i)
		Expect_Pixel(pixels, i, 191, 128, 64, 255);
	EXPECT_FALSE(device->Take_Readback(readback, pixels.data(), 8 * 4));
	EXPECT_EQ(device->Last_Frame_Stats().passes, 1u);
	EXPECT_EQ(device->Frame_Index(), 1u);
}

TEST(RenderDevice, ClearsAndDrawsTheR32FloatShadowTarget)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	if (!device->Caps().shaderPipelines)
		GTEST_SKIP() << "shader pipelines unavailable";
	const auto target = Color_Target(*device, PixelFormat::R32Float, 8, 8);
	ASSERT_TRUE(target);
	std::string error;
	const auto desc = Test_Draw_Desc(*device, PixelFormat::R32Float, R"(#version 450
layout(location=0) in vec4 payload;
layout(location=0) out float depthValue;
void main() { depthValue = payload.r; }
)", error);
	ASSERT_TRUE(desc.vertexLayout) << error;
	const auto pipeline = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(pipeline) << error;
	const std::array<TestVertex, 3> triangle{{
		{-1, -1, 0.5f, 0.25f, 0, 0, 1},
		{0, -1, 0.5f, 0.25f, 0, 0, 1},
		{-1, 1, 0.5f, 0.25f, 0, 0, 1}
	}};
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[0] = 1.0f;
	pass.color[0].clearColor[3] = 1.0f;
	device->Begin_Pass(pass);
	Draw_Test_Vertices(*device, pipeline, triangle);
	device->End_Pass();
	device->End_Frame();

	TextureRegion region;
	region.width = region.height = 8;
	const auto bytes = Read(*device, target, region, 8 * sizeof(float), 8);
	ASSERT_EQ(bytes.size(), 64 * sizeof(float));
	const auto value = [&](unsigned x, unsigned y) {
		float result;
		std::memcpy(&result, bytes.data() + (y * 8 + x) * sizeof(float), sizeof(result));
		return result;
	};
	EXPECT_FLOAT_EQ(value(0, 4), 0.25f);
	EXPECT_FLOAT_EQ(value(7, 4), 1.0f);
}

TEST(RenderDevice, ChecksIndexedDrawsAndReportsWhichOnesItIssued)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	if (!device->Caps().shaderPipelines)
		GTEST_SKIP() << "shader pipelines unavailable";
	const auto target = Color_Target(*device, PixelFormat::BGRA8, 8, 8);
	ASSERT_TRUE(target);
	std::string error;
	const auto desc = Test_Draw_Desc(*device, PixelFormat::BGRA8, R"(#version 450
layout(location=0) in vec4 payload;
layout(location=0) out vec4 color;
void main() { color = payload; }
)", error);
	ASSERT_TRUE(desc.vertexLayout) << error;
	const auto pipeline = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(pipeline) << error;

	const std::array<TestVertex, 4> corners{{
		{-1, -1, 0.5f, 1, 0, 0, 1},
		{0, -1, 0.5f, 1, 0, 0, 1},
		{-1, 1, 0.5f, 1, 0, 0, 1},
		{0, 1, 0.5f, 1, 0, 0, 1}
	}};
	BufferDesc vertexDesc;
	vertexDesc.usage = BufferUsage::Vertex;
	vertexDesc.bytes = sizeof(corners);
	vertexDesc.initialData = corners.data();
	const BufferId vertices = device->Create_Buffer(vertexDesc);
	ASSERT_TRUE(vertices);
	const std::array<std::uint16_t, 6> quad{0, 1, 2, 2, 1, 3};
	BufferDesc indexDesc;
	indexDesc.usage = BufferUsage::Index;
	indexDesc.bytes = sizeof(quad);
	indexDesc.initialData = quad.data();
	const BufferId indices = device->Create_Buffer(indexDesc);
	ASSERT_TRUE(indices);

	const DrawIndexedArguments both{6};
	EXPECT_FALSE(device->Try_Draw_Indexed(both));
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[2] = 1.0f;
	pass.color[0].clearColor[3] = 1.0f;
	device->Begin_Pass(pass);
	const VertexBufferBinding binding{vertices, 0};
	device->Set_Pipeline(pipeline);
	device->Set_Viewport({0, 0, 8, 8});
	device->Set_Scissor({0, 0, 8, 8});
	device->Set_Vertex_Buffers(0, &binding, 1);
	device->Set_Index_Buffer(BufferId{}, 0, IndexFormat::UInt16);
	EXPECT_FALSE(device->Try_Draw_Indexed(both));
	device->Set_Index_Buffer(indices, 0, IndexFormat::UInt16);
	EXPECT_FALSE(device->Try_Draw_Indexed({0}));
	EXPECT_TRUE(device->Try_Draw_Indexed(both));
	device->End_Pass();
	device->End_Frame();
	EXPECT_EQ(device->Last_Frame_Stats().draws, 1u);

	TextureRegion region;
	region.width = region.height = 8;
	const auto pixels = Read(*device, target, region, 32, 8);
	ASSERT_EQ(pixels.size(), 64 * 4);
	for (unsigned y = 0; y < 8; ++y)
		for (unsigned x = 0; x < 8; ++x)
			if (x < 4)
				Expect_Pixel(pixels, y * 8 + x, 0, 0, 255, 255);
			else
				Expect_Pixel(pixels, y * 8 + x, 255, 0, 0, 255);
	device->Release_Buffer(indices);
	device->Release_Buffer(vertices);
}

TEST(RenderDevice, AuditsTheIssuedStateOfEveryListedFrame)
{
	if (TestedBackend != Backend::Vulkan)
		GTEST_SKIP() << "the issued state audit belongs to the Vulkan backend";
	const std::string path = ::testing::TempDir() + "layer-state-frames.jsonl";
	std::remove(path.c_str());
	setenv("GENERALSX_LAYER_DRAW_STATE", path.c_str(), 1);
	setenv("GENERALSX_LAYER_DRAW_STATE_FRAME", "2,4", 1);
	auto device = Make_Device();
	unsetenv("GENERALSX_LAYER_DRAW_STATE");
	unsetenv("GENERALSX_LAYER_DRAW_STATE_FRAME");
	ASSERT_TRUE(device);
	if (!device->Caps().shaderPipelines)
		GTEST_SKIP() << "shader pipelines unavailable";
	const auto target = Color_Target(*device, PixelFormat::BGRA8, 8, 8);
	ASSERT_TRUE(target);
	std::string error;
	auto desc = Test_Draw_Desc(*device, PixelFormat::BGRA8, R"(#version 450
layout(location=0) in vec4 payload;
layout(location=0) out vec4 color;
void main() { color = payload; }
)", error);
	ASSERT_TRUE(desc.vertexLayout) << error;
	desc.label = "audited frame draw";
	const auto pipeline = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(pipeline) << error;
	const std::array<TestVertex, 3> triangle{{
		{-1, -1, 0.5f, 1, 0, 0, 1},
		{1, -1, 0.5f, 1, 0, 0, 1},
		{-1, 1, 0.5f, 1, 0, 0, 1}
	}};
	for (std::uint32_t frame = 1; frame <= 5; ++frame)
	{
		device->Set_Draw_Audit_Frame(frame);
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::Clear;
		device->Begin_Pass(pass);
		Draw_Test_Vertices(*device, pipeline, triangle);
		device->End_Pass();
		device->End_Frame();
	}
	device.reset();

	std::vector<std::uint32_t> frames;
	if (FILE *file = std::fopen(path.c_str(), "r"))
	{
		char line[8192];
		while (std::fgets(line, sizeof(line), file))
		{
			unsigned frame = 0;
			if (std::strstr(line, "audited frame draw") && std::sscanf(line, "{\"frame\":%u,", &frame) == 1)
				frames.push_back(frame);
		}
		std::fclose(file);
	}
	EXPECT_EQ(frames, (std::vector<std::uint32_t>{2, 4}));
	std::remove(path.c_str());
}

TEST(RenderDevice, WorldMeshPipelineAndSamplerMatchLegacyIssuedState)
{
	if (TestedBackend != Backend::Vulkan)
		GTEST_SKIP() << "the issued state audit belongs to the Vulkan backend";
	const std::string path = ::testing::TempDir() + "layer-world-mesh-state.jsonl";
	std::remove(path.c_str());
	setenv("GENERALSX_LAYER_DRAW_STATE", path.c_str(), 1);
	setenv("GENERALSX_LAYER_DRAW_STATE_FRAME", "1", 1);
	auto device = Make_Device();
	unsetenv("GENERALSX_LAYER_DRAW_STATE");
	unsetenv("GENERALSX_LAYER_DRAW_STATE_FRAME");
	ASSERT_TRUE(device);
	if (!device->Caps().shaderPipelines)
		GTEST_SKIP() << "shader pipelines unavailable";
	const auto target = Color_Target(*device, PixelFormat::BGRA8, 8, 8);
	ASSERT_TRUE(target);
	TextureDesc texDesc;
	texDesc.width = 4;
	texDesc.height = 4;
	texDesc.format = PixelFormat::BGRA8;
	texDesc.label = "world mesh tex";
	const auto texture = device->Create_Texture(texDesc);
	ASSERT_TRUE(texture);

	RetailShader::SamplerState samplerState;
	samplerState.minFilter = RetailShader::Filter::Anisotropic;
	samplerState.magFilter = RetailShader::Filter::Linear;
	samplerState.mipFilter = RetailShader::MipFilter::Linear;
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	constexpr std::size_t maxAnisotropySlot = Stage_State_Slot(0, 21);
	snapshots.Changed(maxAnisotropySlot, live.Value(maxAnisotropySlot), 2u);
	live.Set(maxAnisotropySlot, 2u);
	snapshots.Discard_Live(live, false);
	const auto sampler = device->Create_Sampler(
		RetailPass::samplerFor(samplerState, RetailPass::worldSamplerDefaults(live.Value(maxAnisotropySlot).value_or(1))));
	ASSERT_TRUE(sampler);

	std::string error;
	auto base = Test_Draw_Desc(*device, PixelFormat::BGRA8, R"(#version 450
layout(location=0) in vec4 payload;
layout(location=0) out vec4 color;
void main() { color = payload; }
)", error);
	ASSERT_TRUE(base.vertexLayout) << error;
	const auto psWords = RetailShader::spirvFromGlsl(R"(#version 450
layout(set = 0, binding = 2) uniform sampler2D tex0;
layout(location=0) in vec4 payload;
layout(location=0) out vec4 color;
void main() { color = payload * texture(tex0, vec2(0.5, 0.5)); }
)", true, error);
	ASSERT_TRUE(psWords) << error;
	ShaderDesc psDesc;
	psDesc.stage = ShaderStage::Pixel;
	psDesc.spirv = psWords->data();
	psDesc.spirvWords = psWords->size();
	psDesc.textureSlotMask = 1u;
	base.pixelShader = device->Create_Shader(psDesc, &error);
	ASSERT_TRUE(base.pixelShader) << error;
	base.label = "world mesh state";
	RetailShader::PassState passState;
	const auto pipelineDesc = RetailPass::worldPipelineFor(passState, base);
	const auto pipeline = device->Create_Pipeline(pipelineDesc, &error);
	ASSERT_TRUE(pipeline) << error;

	const std::array<TestVertex, 3> triangle{{
		{-1, -1, 0.5f, 1, 0, 0, 1},
		{1, -1, 0.5f, 1, 0, 0, 1},
		{-1, 1, 0.5f, 1, 0, 0, 1}
	}};
	device->Set_Draw_Audit_Frame(1);
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device->Begin_Pass(pass);
	const TextureBinding binding{texture, sampler};
	ASSERT_TRUE(device->Set_Textures(ShaderStage::Pixel, 0, &binding, 1));
	Draw_Test_Vertices(*device, pipeline, triangle);
	device->End_Pass();
	device->End_Frame();
	device.reset();

	std::string record;
	if (FILE *file = std::fopen(path.c_str(), "r"))
	{
		char line[8192];
		while (std::fgets(line, sizeof(line), file))
			if (std::strstr(line, "world mesh state"))
				record = line;
		std::fclose(file);
	}
	ASSERT_FALSE(record.empty());
	EXPECT_NE(record.find("\"writeMask\":7"), std::string::npos) << record;
	EXPECT_NE(record.find("\"anisotropy\":2"), std::string::npos) << record;
	std::remove(path.c_str());
}

TEST(RenderDevice, StencilVolumeWrapAndClampSurviveTheFillPass)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	if (!device->Caps().shaderPipelines)
		GTEST_SKIP() << "shader pipelines unavailable";
	const auto color = Color_Target(*device, PixelFormat::BGRA8, 8, 8);
	ASSERT_TRUE(color);
	TextureDesc depth;
	depth.width = depth.height = 8;
	depth.format = device->Caps().depth24Stencil8 ? PixelFormat::Depth24Stencil8 : PixelFormat::Depth32FloatStencil8;
	depth.usage = TextureUsage::DepthTarget;
	const auto stencil = device->Create_Texture(depth);
	ASSERT_TRUE(stencil);

	std::string error;
	auto desc = Test_Draw_Desc(*device, PixelFormat::BGRA8, R"(#version 450
layout(location=0) in vec4 payload;
layout(location=0) out vec4 color;
void main() { color = payload; }
)", error);
	ASSERT_TRUE(desc.vertexLayout) << error;
	desc.targets.depth = depth.format;
	desc.topology = Topology::TriangleStrip;
	desc.depthStencil.depthTest = true;
	desc.depthStencil.stencilTest = true;
	desc.blend[0].writeMask = 0;
	desc.depthStencil.front.pass = desc.depthStencil.back.pass = StencilOperation::IncrementWrap;
	const auto increment = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(increment) << error;
	desc.depthStencil.front.pass = desc.depthStencil.back.pass = StencilOperation::DecrementClamp;
	const auto decrement = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(decrement) << error;
	desc.depthStencil.depthCompare = CompareFunction::Always;
	desc.depthStencil.stencilReadMask = 0x7f;
	desc.depthStencil.front.compare = desc.depthStencil.back.compare = CompareFunction::LessEqual;
	desc.depthStencil.front.pass = desc.depthStencil.back.pass = StencilOperation::Keep;
	desc.blend[0].enabled = true;
	desc.blend[0].writeMask = ColorWriteRed | ColorWriteGreen | ColorWriteBlue;
	desc.blend[0].sourceColor = BlendFactor::DestinationColor;
	desc.blend[0].destinationColor = BlendFactor::Zero;
	const auto fill = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(fill) << error;

	const auto strip = [](float left, float bottom, float right, float top) {
		return std::array<TestVertex, 4>{{
			{left, bottom, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f},
			{right, bottom, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f},
			{left, top, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f},
			{right, top, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f}
		}};
	};
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = color;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[0] = 0.8f;
	pass.color[0].clearColor[1] = 0.6f;
	pass.color[0].clearColor[2] = 0.4f;
	pass.color[0].clearColor[3] = 1.0f;
	pass.depth.texture = stencil;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.stencilLoad = LoadAction::Clear;
	pass.depth.clearStencil = 0xff;
	device->Begin_Pass(pass);
	Draw_Test_Vertices(*device, increment, strip(-1, -1, 0, 1));
	Draw_Test_Vertices(*device, decrement, strip(-1, -1, 1, 0));
	device->End_Pass();

	pass.color[0].load = LoadAction::Load;
	pass.depth.depthLoad = LoadAction::Load;
	pass.depth.stencilLoad = LoadAction::Load;
	device->Begin_Pass(pass);
	device->Set_Stencil_Reference(1);
	Draw_Test_Vertices(*device, fill, strip(-1, -1, 1, 1));
	device->End_Pass();
	device->End_Frame();

	TextureRegion region;
	region.width = region.height = 8;
	const auto pixels = Read(*device, color, region, 32, 8);
	ASSERT_EQ(pixels.size(), 64 * 4);
	for (unsigned y = 0; y < 8; ++y)
		for (unsigned x = 0; x < 8; ++x)
			if (x < 4)
				Expect_Pixel(pixels, y * 8 + x, 102, 153, 204, 255);
			else
				Expect_Pixel(pixels, y * 8 + x, 51, 77, 102, 255);
}

TEST(RenderDevice, LeavesUnclearedPixelsWhenLoading)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId target = Color_Target(*device, PixelFormat::BGRA8, 4, 4);
	device->Begin_Frame();
	Clear_Pass(*device, target, 1.0f, 0.0f, 0.0f, 1.0f);
	PassDesc load;
	load.colorCount = 1;
	load.color[0].texture = target;
	load.color[0].load = LoadAction::Load;
	device->Begin_Pass(load);
	device->End_Pass();
	device->End_Frame();
	TextureRegion region;
	region.width = 4;
	region.height = 4;
	const auto pixels = Read(*device, target, region, 16, 4);
	for (std::size_t i = 0; i < 16; ++i)
		Expect_Pixel(pixels, i, 0, 0, 255, 255);
}

struct FormatCase
{
	PixelFormat format;
	const char *name;
};

class UploadRoundTrip : public ::testing::TestWithParam<FormatCase>
{
};

std::vector<std::uint8_t> Pattern(std::size_t bytes, std::uint8_t seed)
{
	std::vector<std::uint8_t> data(bytes);
	for (std::size_t i = 0; i < bytes; ++i)
		data[i] = static_cast<std::uint8_t>(seed + i * 37 + (i >> 5));
	return data;
}

TEST_P(UploadRoundTrip, ReturnsTheUploadedBytes)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const PixelFormat format = GetParam().format;
	const FormatInfo info = Format_Info(format);
	if (info.blockWidth > 1 && !device->Caps().bcTextures)
		GTEST_SKIP() << "no BC textures";
	TextureDesc desc;
	desc.format = format;
	desc.width = 16;
	desc.height = 16;
	desc.levels = 2;
	const TextureId texture = device->Create_Texture(desc);
	ASSERT_TRUE(texture) << GetParam().name;

	for (std::uint32_t level = 0; level < 2; ++level)
	{
		const std::uint32_t size = 16 >> level;
		const std::uint32_t rowBytes = (size + info.blockWidth - 1) / info.blockWidth * info.blockBytes;
		const std::uint32_t rows = (size + info.blockHeight - 1) / info.blockHeight;
		const auto data = Pattern(std::size_t(rowBytes) * rows, std::uint8_t(level * 11 + 3));
		TextureRegion region;
		region.level = level;
		region.width = size;
		region.height = size;
		device->Upload_Texture(texture, region, data.data(), rowBytes, 0);
		EXPECT_EQ(Read(*device, texture, region, rowBytes, rows), data) << GetParam().name << " level " << level;
	}

	TextureRegion part;
	part.x = 4;
	part.y = 8;
	part.width = 8;
	part.height = 4;
	const std::uint32_t partRowBytes = 8 / info.blockWidth * info.blockBytes;
	const std::uint32_t partRows = 4 / info.blockHeight;
	const auto partData = Pattern(std::size_t(partRowBytes) * partRows, 200);
	device->Begin_Frame();
	device->Upload_Texture(texture, part, partData.data(), partRowBytes, 0);
	device->End_Frame();
	EXPECT_EQ(Read(*device, texture, part, partRowBytes, partRows), partData) << GetParam().name << " region";
}

INSTANTIATE_TEST_SUITE_P(Formats, UploadRoundTrip,
	::testing::Values(FormatCase{PixelFormat::RGBA8, "RGBA8"}, FormatCase{PixelFormat::BGRA8, "BGRA8"},
		FormatCase{PixelFormat::BGRX8, "BGRX8"}, FormatCase{PixelFormat::RGBA16Float, "RGBA16Float"},
		FormatCase{PixelFormat::R8, "R8"}, FormatCase{PixelFormat::A8, "A8"}, FormatCase{PixelFormat::RG8Snorm, "RG8Snorm"},
		FormatCase{PixelFormat::RGBA8Snorm, "RGBA8Snorm"}, FormatCase{PixelFormat::R32Float, "R32Float"}, FormatCase{PixelFormat::RGBA32Float, "RGBA32Float"},
		FormatCase{PixelFormat::BC1, "BC1"}, FormatCase{PixelFormat::BC2, "BC2"}, FormatCase{PixelFormat::BC3, "BC3"}),
	[](const ::testing::TestParamInfo<FormatCase> &info) { return std::string(info.param.name); });

TEST(RenderDevice, CreatesEveryColourFormatTheCapsPromise)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const Capabilities &caps = device->Caps();
	struct Case
	{
		PixelFormat format;
		const char *name;
		bool promised;
		bool target;
	};
	const Case cases[] = {{PixelFormat::RGBA8, "RGBA8", true, true}, {PixelFormat::BGRA8, "BGRA8", true, true},
		{PixelFormat::BGRX8, "BGRX8", true, true}, {PixelFormat::RGBA16Float, "RGBA16Float", true, true},
		{PixelFormat::R8, "R8", true, true}, {PixelFormat::A8, "A8", true, false},
		{PixelFormat::RG8Snorm, "RG8Snorm", true, false}, {PixelFormat::RGBA8Snorm, "RGBA8Snorm", true, false},
		{PixelFormat::R32Float, "R32Float", true, true}, {PixelFormat::BC1, "BC1", caps.bcTextures, false},
		{PixelFormat::BC2, "BC2", caps.bcTextures, false}, {PixelFormat::BC3, "BC3", caps.bcTextures, false},
		{PixelFormat::BGR5A1, "BGR5A1", caps.packed16, true}, {PixelFormat::BGR5X1, "BGR5X1", caps.packed16, true},
		{PixelFormat::B5G6R5, "B5G6R5", caps.packed16, true}};
	for (const Case &test : cases)
	{
		if (!test.promised)
			continue;
		TextureDesc desc;
		desc.format = test.format;
		desc.width = 64;
		desc.height = 64;
		desc.levels = 7;
		desc.usage = TextureUsage::Sampled | TextureUsage::CopySource | TextureUsage::CopyDestination;
		const TextureId sampled = device->Create_Texture(desc);
		EXPECT_TRUE(sampled) << test.name << " sampled";
		device->Release_Texture(sampled);
		if (!test.target)
			continue;
		desc.levels = 1;
		desc.usage = desc.usage | TextureUsage::ColorTarget;
		const TextureId target = device->Create_Texture(desc);
		EXPECT_TRUE(target) << test.name << " target";
		device->Release_Texture(target);
	}
}

TEST(RenderDevice, CreatesTheDepthFormatsTheCapsAllow)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	for (const PixelFormat format : {PixelFormat::Depth16, PixelFormat::Depth32Float, PixelFormat::Depth32FloatStencil8})
	{
		TextureDesc desc;
		desc.format = format;
		desc.width = 8;
		desc.height = 8;
		desc.usage = TextureUsage::DepthTarget;
		EXPECT_TRUE(device->Create_Texture(desc));
	}
	TextureDesc packed;
	packed.format = PixelFormat::Depth24Stencil8;
	packed.usage = TextureUsage::DepthTarget;
	EXPECT_EQ(bool(device->Create_Texture(packed)), device->Caps().depth24Stencil8);
}

TEST(RenderDevice, ClearsAnRGBA32FloatTargetToTheExactBits)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId target = Color_Target(*device, PixelFormat::RGBA32Float, 4, 2);
	ASSERT_TRUE(target);
	const float clear[4] = {0.1f, -3.0e-7f, 1.0f / 3.0f, 65537.5f};
	device->Begin_Frame();
	Clear_Pass(*device, target, clear[0], clear[1], clear[2], clear[3]);
	device->End_Frame();
	TextureRegion region;
	region.width = 4;
	region.height = 2;
	const auto pixels = Read(*device, target, region, 4 * 16, 2);
	ASSERT_EQ(pixels.size(), std::size_t(4 * 16 * 2));
	for (std::size_t pixel = 0; pixel < 8; ++pixel)
		for (std::size_t channel = 0; channel < 4; ++channel)
		{
			std::uint32_t read = 0, expected = 0;
			std::memcpy(&read, pixels.data() + pixel * 16 + channel * 4, 4);
			std::memcpy(&expected, &clear[channel], 4);
			EXPECT_EQ(read, expected) << "pixel " << pixel << " channel " << channel;
		}
}

TEST(RenderDevice, PrintsWhetherFloat32TargetsFilterAndBlend)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const Capabilities &caps = device->Caps();
	std::printf("caps %s float32Filterable=%d float32Blendable=%d\n", caps.backendName.c_str(), caps.float32Filterable,
		caps.float32Blendable);
}

TEST(RenderDevice, Float32BlendAndFilterRequireTheirOwnCaps)
{
	Capabilities caps;
	PipelineDesc pipeline;
	pipeline.targets.colorCount = 1;
	pipeline.blend[0].enabled = true;
	SamplerDesc sampler;
	for (const PixelFormat format : {PixelFormat::R32Float, PixelFormat::RGBA32Float})
	{
		pipeline.targets.color[0] = format;
		EXPECT_FALSE(Supports_Target_Blend(caps, pipeline));
		EXPECT_FALSE(Supports_Texture_Filter(caps, format, sampler));
		caps.float32Blendable = true;
		EXPECT_TRUE(Supports_Target_Blend(caps, pipeline));
		EXPECT_FALSE(Supports_Texture_Filter(caps, format, sampler));
		caps.float32Blendable = false;
		caps.float32Filterable = true;
		EXPECT_FALSE(Supports_Target_Blend(caps, pipeline));
		EXPECT_TRUE(Supports_Texture_Filter(caps, format, sampler));
		caps.float32Filterable = false;
	}
	pipeline.blend[0].enabled = false;
	EXPECT_TRUE(Supports_Target_Blend(caps, pipeline));
	sampler.minFilter = Filter::Nearest;
	sampler.magFilter = Filter::Nearest;
	sampler.mipFilter = MipFilter::Nearest;
	EXPECT_TRUE(Supports_Texture_Filter(caps, PixelFormat::R32Float, sampler));
	sampler.mipFilter = MipFilter::Linear;
	EXPECT_FALSE(Supports_Texture_Filter(caps, PixelFormat::R32Float, sampler));
	EXPECT_TRUE(Supports_Texture_Filter(caps, PixelFormat::RGBA16Float, sampler));
}

TEST(RenderDevice, ClearsDepthAndStencilInAPass)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId color = Color_Target(*device, PixelFormat::BGRA8, 4, 4);
	TextureDesc depthDesc;
	depthDesc.format = PixelFormat::Depth32FloatStencil8;
	depthDesc.width = 4;
	depthDesc.height = 4;
	depthDesc.usage = TextureUsage::DepthTarget;
	const TextureId depth = device->Create_Texture(depthDesc);
	ASSERT_TRUE(depth);
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = color;
	pass.color[0].load = LoadAction::Clear;
	pass.depth.texture = depth;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.stencilLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::DontCare;
	pass.depth.stencilStore = StoreAction::DontCare;
	device->Begin_Pass(pass);
	device->Set_Viewport({0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 1.0f});
	device->Set_Scissor({-2, -2, 100, 100});
	device->Set_Stencil_Reference(3);
	device->End_Pass();
	device->End_Frame();
	EXPECT_EQ(device->Last_Frame_Stats().passes, 1u);
}

TEST(RenderDevice, UploadsDuringAFrameLandBeforeItsPasses)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId target = Color_Target(*device, PixelFormat::BGRA8, 4, 4);
	const std::vector<std::uint8_t> white(4 * 4 * 4, 0xFF);
	TextureRegion region;
	region.width = 4;
	region.height = 4;
	device->Begin_Frame();
	Clear_Pass(*device, target, 0.0f, 0.0f, 1.0f, 1.0f);
	device->Upload_Texture(target, region, white.data(), 16, 0);
	device->End_Frame();
	const auto pixels = Read(*device, target, region, 16, 4);
	for (std::size_t i = 0; i < 16; ++i)
		Expect_Pixel(pixels, i, 255, 0, 0, 255);
}

TEST(RenderDevice, LooseUploadsLandInOrderBeforeAReadback)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId first = Color_Target(*device, PixelFormat::BGRA8, 8, 8);
	const TextureId second = Color_Target(*device, PixelFormat::BGRA8, 8, 8);
	TextureRegion region;
	region.width = 8;
	region.height = 8;
	const auto older = Pattern(8 * 8 * 4, 1);
	const auto newer = Pattern(8 * 8 * 4, 90);
	device->Upload_Texture(first, region, older.data(), 32, 0);
	device->Upload_Texture(first, region, newer.data(), 32, 0);
	device->Copy_Texture(first, region, second, region);
	device->Upload_Texture(first, region, older.data(), 32, 0);
	EXPECT_EQ(Read(*device, second, region, 32, 8), newer);
	EXPECT_EQ(Read(*device, first, region, 32, 8), older);
}

TEST(RenderDevice, ManySmallUploadsBuildOneImage)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId texture = Color_Target(*device, PixelFormat::BGRA8, 64, 64);
	const auto whole = Pattern(64 * 64 * 4, 7);
	for (std::uint32_t y = 0; y < 64; y += 4)
		for (std::uint32_t x = 0; x < 64; x += 4)
		{
			std::vector<std::uint8_t> tile(4 * 4 * 4);
			for (std::uint32_t row = 0; row < 4; ++row)
				std::copy_n(whole.begin() + ((y + row) * 64 + x) * 4, 16, tile.begin() + row * 16);
			TextureRegion region;
			region.x = x;
			region.y = y;
			region.width = 4;
			region.height = 4;
			device->Upload_Texture(texture, region, tile.data(), 16, 0);
		}
	TextureRegion all;
	all.width = 64;
	all.height = 64;
	EXPECT_EQ(Read(*device, texture, all, 256, 64), whole);
}

TEST(RenderDevice, UploadsLargerThanTheStagingChunkArrive)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId texture = Color_Target(*device, PixelFormat::BGRA8, 2048, 2048);
	TextureRegion region;
	region.width = 2048;
	region.height = 2048;
	std::vector<std::uint8_t> data;
	for (std::uint8_t seed = 0; seed < 5; ++seed)
	{
		data = Pattern(std::size_t(2048) * 2048 * 4, std::uint8_t(seed * 40));
		device->Upload_Texture(texture, region, data.data(), 2048 * 4, 0);
	}
	EXPECT_EQ(Read(*device, texture, region, 2048 * 4, 2048), data);
	data = Pattern(std::size_t(2048) * 2048 * 4, 33);
	device->Begin_Frame();
	device->Upload_Texture(texture, region, data.data(), 2048 * 4, 0);
	device->End_Frame();
	EXPECT_EQ(Read(*device, texture, region, 2048 * 4, 2048), data);
}

TEST(RenderDevice, ReleasesATextureWhoseUploadIsStillPending)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const TextureId doomed = Color_Target(*device, PixelFormat::BGRA8, 16, 16);
	const TextureId kept = Color_Target(*device, PixelFormat::BGRA8, 16, 16);
	TextureRegion region;
	region.width = 16;
	region.height = 16;
	const auto data = Pattern(16 * 16 * 4, 5);
	device->Upload_Texture(doomed, region, data.data(), 64, 0);
	device->Release_Texture(doomed);
	device->Upload_Texture(kept, region, data.data(), 64, 0);
	EXPECT_EQ(Read(*device, kept, region, 64, 16), data);
	device->Begin_Frame();
	device->End_Frame();
	EXPECT_EQ(Read(*device, kept, region, 64, 16), data);
}

TEST(RenderDevice, ClearsOneCubeFaceAndMipLevelAsATarget)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureDesc desc;
	desc.kind = TextureKind::Cube;
	desc.format = PixelFormat::BGRA8;
	desc.width = 8;
	desc.height = 8;
	desc.levels = 2;
	desc.usage = TextureUsage::Sampled | TextureUsage::ColorTarget | TextureUsage::CopySource | TextureUsage::CopyDestination;
	const TextureId cube = device->Create_Texture(desc);
	ASSERT_TRUE(cube);
	device->Begin_Frame();
	for (std::uint32_t face = 0; face < 6; ++face)
		for (std::uint32_t level = 0; level < 2; ++level)
		{
			PassDesc pass;
			pass.colorCount = 1;
			pass.color[0].texture = cube;
			pass.color[0].level = level;
			pass.color[0].slice = face;
			pass.color[0].load = LoadAction::Clear;
			pass.color[0].clearColor[0] = float(face) / 8.0f;
			pass.color[0].clearColor[1] = float(level) / 2.0f;
			pass.color[0].clearColor[3] = 1.0f;
			device->Begin_Pass(pass);
			device->End_Pass();
		}
	device->End_Frame();
	for (std::uint32_t face = 0; face < 6; ++face)
		for (std::uint32_t level = 0; level < 2; ++level)
		{
			const std::uint32_t size = 8 >> level;
			TextureRegion region;
			region.slice = face;
			region.level = level;
			region.width = size;
			region.height = size;
			const auto pixels = Read(*device, cube, region, size * 4, size);
			for (std::size_t i = 0; i < std::size_t(size) * size; i += size + 1)
				Expect_Pixel(pixels, i, 0, int(std::lround(level * 127.5f)), int(std::lround(face * 255.0f / 8.0f)), 255);
		}
}

TEST(RenderDevice, TransientMemoryRotatesOverFramesInFlight)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	EXPECT_FALSE(device->Allocate_Transient(BufferUsage::Uniform, 64));
	std::vector<TransientAllocation> first;
	for (std::uint32_t frame = 0; frame < 6; ++frame)
	{
		device->Begin_Frame();
		std::vector<TransientAllocation> allocations;
		for (std::uint32_t bytes : {100u, 5u << 20, 5u << 20, 20u << 20})
		{
			const TransientAllocation allocation = device->Allocate_Transient(BufferUsage::Vertex, bytes);
			ASSERT_TRUE(allocation);
			EXPECT_EQ(allocation.offset % 256, 0u);
			std::memset(allocation.cpu, int(frame), bytes);
			allocations.push_back(allocation);
		}
		EXPECT_EQ(allocations[0].offset, 0u);
		EXPECT_EQ(allocations[1].offset, 0u);
		EXPECT_NE(allocations[1].buffer.value, allocations[0].buffer.value);
		EXPECT_NE(allocations[2].buffer.value, allocations[1].buffer.value);
		EXPECT_NE(allocations[3].buffer.value, allocations[2].buffer.value);
		if (frame == 0)
			first = allocations;
		if (frame % FramesInFlight == 0)
			for (std::size_t i = 0; i < allocations.size(); ++i)
				EXPECT_EQ(allocations[i].buffer.value, first[i].buffer.value) << "frame " << frame;
		else
			EXPECT_NE(allocations[0].buffer.value, first[0].buffer.value);
		device->End_Frame();
		EXPECT_GE(device->Last_Frame_Stats().transientBytes, (30ull << 20));
	}
}

TEST(RenderDevice, TransientHeldCountsEveryChunkOfBothSlotsAndPeakKeepsTheLargestFrame)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	constexpr std::uint64_t MiB = 1ull << 20;
	const auto frame = [&](std::initializer_list<std::uint32_t> sizes) {
		device->Begin_Frame();
		for (std::uint32_t bytes : sizes)
			EXPECT_TRUE(device->Allocate_Transient(BufferUsage::Vertex, bytes));
		device->End_Frame();
		return device->Last_Frame_Stats();
	};
	FrameStats stats = frame({100u, 5u << 20, 5u << 20, 20u << 20});
	EXPECT_EQ(stats.transientHeldBytes, 31 * MiB);
	const std::uint64_t heavy = stats.transientBytes;
	EXPECT_GE(heavy, 30 * MiB);
	EXPECT_EQ(stats.transientPeakBytes, heavy);
	stats = frame({1u << 20});
	EXPECT_EQ(stats.transientHeldBytes, 32 * MiB);
	EXPECT_EQ(stats.transientPeakBytes, heavy);
	for (int light = 0; light < 4; ++light)
	{
		stats = frame({1u << 20});
		EXPECT_EQ(stats.transientHeldBytes, 32 * MiB);
		EXPECT_EQ(stats.transientPeakBytes, heavy);
	}
	stats = frame({30u << 20, 30u << 20});
	EXPECT_EQ(stats.transientHeldBytes, 92 * MiB);
	EXPECT_GE(stats.transientPeakBytes, 60 * MiB);
	EXPECT_EQ(stats.transientPeakBytes, stats.transientBytes);
}

TEST(RenderDevice, TransientChunksStartAtOneMebibyteAndDoubleUpToEight)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	constexpr std::uint64_t MiB = 1ull << 20;
	device->Begin_Frame();
	for (int piece = 0; piece < 23; ++piece)
		EXPECT_TRUE(device->Allocate_Transient(BufferUsage::Vertex, 1u << 20));
	device->End_Frame();
	EXPECT_EQ(device->Last_Frame_Stats().transientHeldBytes, 23 * MiB);
	device->Begin_Frame();
	EXPECT_TRUE(device->Allocate_Transient(BufferUsage::Vertex, 64));
	device->End_Frame();
	EXPECT_EQ(device->Last_Frame_Stats().transientHeldBytes, 24 * MiB);
}

std::vector<std::uint8_t> Read_Bytes(Device &device, BufferId buffer, std::uint32_t offset, std::uint32_t bytes)
{
	const ReadbackId readback = device.Read_Buffer(buffer, offset, bytes);
	EXPECT_TRUE(readback);
	if (!readback)
		return {};
	EXPECT_TRUE(Wait(device, readback));
	std::vector<std::uint8_t> data(bytes);
	EXPECT_TRUE(device.Take_Readback(readback, data.data(), bytes));
	return data;
}

TEST(RenderDevice, FlushesAndCountsUploadsBeforeAFrame)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	device->Flush_Uploads();
	EXPECT_EQ(device->Flush_Uploads(), 0u);
	const std::vector<std::uint8_t> data(256, 0x7d);
	const BufferDesc desc{BufferUsage::Vertex, 256, data.data()};
	const BufferId buffer = device->Create_Buffer(desc);
	ASSERT_TRUE(buffer);
	const TextureId texture = Color_Target(*device, PixelFormat::RGBA8, 64, 1);
	ASSERT_TRUE(texture);
	TextureRegion region;
	region.width = 64;
	region.height = 1;
	device->Upload_Texture(texture, region, data.data(), 256, 256);
	EXPECT_EQ(device->Flush_Uploads(), 2u);
	EXPECT_EQ(device->Flush_Uploads(), 0u);
	EXPECT_EQ(device->Frame_Index(), 0u);
	EXPECT_EQ(Read_Bytes(*device, buffer, 0, 256), data);
	EXPECT_EQ(Read(*device, texture, region, 256, 1), data);
	device->Release_Texture(texture);
	device->Release_Buffer(buffer);
}

TEST(RenderDevice, ReadsBackWhatABufferHolds)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::vector<std::uint8_t> expected(4096);
	for (std::size_t i = 0; i < expected.size(); ++i)
		expected[i] = static_cast<std::uint8_t>(i * 7 + 3);
	BufferDesc desc;
	desc.usage = BufferUsage::Vertex;
	desc.bytes = static_cast<std::uint32_t>(expected.size());
	desc.initialData = expected.data();
	const BufferId buffer = device->Create_Buffer(desc);
	ASSERT_TRUE(buffer);
	EXPECT_EQ(Read_Bytes(*device, buffer, 0, desc.bytes), expected);

	std::vector<std::uint8_t> patch(300, 0xa5);
	device->Update_Buffer(buffer, 1000, patch.data(), static_cast<std::uint32_t>(patch.size()));
	std::copy(patch.begin(), patch.end(), expected.begin() + 1000);
	EXPECT_EQ(Read_Bytes(*device, buffer, 0, desc.bytes), expected);
	EXPECT_EQ(Read_Bytes(*device, buffer, 996, 8),
		std::vector<std::uint8_t>(expected.begin() + 996, expected.begin() + 1004));

	device->Begin_Frame();
	std::vector<std::uint8_t> inFrame(16, 0x3c);
	device->Update_Buffer(buffer, 4080, inFrame.data(), 16);
	const ReadbackId readback = device->Read_Buffer(buffer, 4080, 16);
	device->End_Frame();
	ASSERT_TRUE(readback);
	ASSERT_TRUE(Wait(*device, readback));
	std::vector<std::uint8_t> tail(16);
	ASSERT_TRUE(device->Take_Readback(readback, tail.data(), 16));
	EXPECT_EQ(tail, inFrame);

	EXPECT_FALSE(device->Read_Buffer(buffer, 4090, 16));
	EXPECT_FALSE(device->Read_Buffer(buffer, 0, 0));
	EXPECT_FALSE(device->Read_Buffer(BufferId{}, 0, 4));
	device->Release_Buffer(buffer);
}

TEST(RenderDevice, CachesSamplersByDescription)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	SamplerDesc linear;
	const SamplerId a = device->Create_Sampler(linear);
	ASSERT_TRUE(a);
	EXPECT_EQ(device->Create_Sampler(linear).value, a.value);
	SamplerDesc ignoredAnisotropy = linear;
	ignoredAnisotropy.maxAnisotropy = 8;
	EXPECT_EQ(device->Create_Sampler(ignoredAnisotropy).value, a.value);
	SamplerDesc anisotropic = linear;
	anisotropic.minFilter = Filter::Anisotropic;
	anisotropic.maxAnisotropy = 4;
	SamplerDesc anisotropic8 = anisotropic;
	anisotropic8.maxAnisotropy = 8;
	const SamplerId b = device->Create_Sampler(anisotropic);
	const SamplerId c = device->Create_Sampler(anisotropic8);
	EXPECT_NE(b.value, a.value);
	EXPECT_NE(c.value, b.value);
	SamplerDesc clamp = linear;
	clamp.addressU = AddressMode::Clamp;
	EXPECT_NE(device->Create_Sampler(clamp).value, a.value);
}

std::vector<std::uint8_t> Present(Device &device, const std::uint16_t *ramp)
{
	device.Resize_Backbuffer(16, 8);
	const TextureId source = Color_Target(device, PixelFormat::BGRA8, 8, 8);
	std::vector<std::uint8_t> red(8 * 8 * 4);
	for (std::size_t i = 0; i < 64; ++i)
	{
		red[i * 4 + 0] = 0;
		red[i * 4 + 1] = 0;
		red[i * 4 + 2] = 255;
		red[i * 4 + 3] = 255;
	}
	TextureRegion region;
	region.width = 8;
	region.height = 8;
	device.Upload_Texture(source, region, red.data(), 32, 0);
	device.Begin_Frame();
	PresentDesc present;
	present.source = source;
	present.destination = {4, 0, 8, 8};
	present.gammaRamp = ramp;
	device.Present_Texture(present);
	device.End_Frame();
	TextureRegion whole;
	whole.width = 16;
	whole.height = 8;
	return Read(device, device.Backbuffer(), whole, 64, 8);
}

TEST(RenderDevice, PresentsIntoTheFitRectWithBars)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const auto pixels = Present(*device, nullptr);
	for (std::size_t y = 0; y < 8; ++y)
		for (std::size_t x = 0; x < 16; ++x)
		{
			const bool inside = x >= 4 && x < 12;
			Expect_Pixel(pixels, y * 16 + x, 0, 0, inside ? 255 : 0, 255);
		}
}

TEST(RenderDevice, PresentsThroughTheGammaRamp)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::vector<std::uint16_t> ramp(3 * 256);
	for (std::size_t channel = 0; channel < 3; ++channel)
		for (std::size_t i = 0; i < 256; ++i)
			ramp[channel * 256 + i] = std::uint16_t(65535 - i * 257);
	const auto pixels = Present(*device, ramp.data());
	Expect_Pixel(pixels, 0, 0, 0, 0, 255);
	Expect_Pixel(pixels, 6, 255, 255, 0, 255);
}

TEST(RenderDevice, RefusesWhatWaitsForLaterChunks)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::string error;
	EXPECT_FALSE(device->Create_Shader(ShaderDesc{}, &error));
	EXPECT_FALSE(error.empty());
	PipelineDesc points;
	points.topology = Topology::PointList;
	error.clear();
	EXPECT_FALSE(device->Create_Pipeline(points, &error));
	EXPECT_FALSE(error.empty());
	EXPECT_EQ(device->Pipeline_Cache_Size(), 0u);
}

TEST(RenderDevice, SamplesR32FloatWithOnesInMissingChannels)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	if (!device->Caps().shaderPipelines)
		GTEST_SKIP() << "shader pipelines unavailable";
	const auto target = Color_Target(*device, PixelFormat::BGRA8, 4, 4);
	ASSERT_TRUE(target);
	TextureDesc r32Desc;
	r32Desc.width = 2;
	r32Desc.height = 2;
	r32Desc.format = PixelFormat::R32Float;
	r32Desc.usage = TextureUsage::Sampled | TextureUsage::ColorTarget | TextureUsage::CopyDestination;
	r32Desc.label = "r32f swizzle";
	const auto r32Tex = device->Create_Texture(r32Desc);
	ASSERT_TRUE(r32Tex);
	const std::array<float, 4> texels{0.25f, 0.25f, 0.25f, 0.25f};
	device->Upload_Texture(r32Tex, {.width = 2, .height = 2}, texels.data(), 2 * sizeof(float), 0);

	SamplerDesc sampDesc;
	sampDesc.minFilter = Filter::Nearest;
	sampDesc.magFilter = Filter::Nearest;
	sampDesc.mipFilter = MipFilter::None;
	const auto sampler = device->Create_Sampler(sampDesc);
	ASSERT_TRUE(sampler);

	std::string error;
	auto desc = Test_Draw_Desc(*device, PixelFormat::BGRA8, R"(#version 450
layout(location=0) in vec4 payload;
layout(location=0) out vec4 color;
void main() { color = payload; }
)", error);
	ASSERT_TRUE(desc.vertexLayout) << error;
	const auto psWords = RetailShader::spirvFromGlsl(R"(#version 450
layout(set = 0, binding = 2) uniform sampler2D tex0;
layout(location=0) in vec4 payload;
layout(location=0) out vec4 color;
void main() { color = texture(tex0, vec2(0.5, 0.5)); }
)", true, error);
	ASSERT_TRUE(psWords) << error;
	ShaderDesc psDesc;
	psDesc.stage = ShaderStage::Pixel;
	psDesc.spirv = psWords->data();
	psDesc.spirvWords = psWords->size();
	psDesc.textureSlotMask = 1u;
	desc.pixelShader = device->Create_Shader(psDesc, &error);
	ASSERT_TRUE(desc.pixelShader) << error;
	const auto pipeline = device->Create_Pipeline(desc, &error);
	ASSERT_TRUE(pipeline) << error;

	const std::array<TestVertex, 3> quad{{
		{-1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f},
		{ 3.0f, -1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f},
		{-1.0f,  3.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f},
	}};
	device->Begin_Frame();
	const auto vb = device->Allocate_Transient(BufferUsage::Vertex, static_cast<std::uint32_t>(sizeof(quad)));
	ASSERT_TRUE(vb);
	std::memcpy(vb.cpu, quad.data(), sizeof(quad));
	device->Flush_Uploads();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device->Begin_Pass(pass);
	device->Set_Pipeline(pipeline);
	device->Set_Viewport({0, 0, 4, 4, 0, 1});
	device->Set_Scissor({0, 0, 4, 4});
	const TextureBinding binding{r32Tex, sampler};
	ASSERT_TRUE(device->Set_Textures(ShaderStage::Pixel, 0, &binding, 1));
	const VertexBufferBinding vbBind{vb.buffer, vb.offset};
	device->Set_Vertex_Buffers(0, &vbBind, 1);
	device->Draw({3});
	device->End_Pass();
	const auto read = device->Read_Texture(target, {.width = 4, .height = 4});
	device->End_Frame();
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(read) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint8_t> pixels(4 * 4 * 4);
	ASSERT_TRUE(device->Take_Readback(read, pixels.data(), 4 * 4));
	Expect_Pixel(pixels, 0, 255, 255, 64, 255);
}
}
