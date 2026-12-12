#include "Backend/VulkanShaders.h"
#include "RenderDevice.h"
#include "RetailShader/Spirv.h"

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace
{
using namespace Render;

std::vector<std::uint32_t> Compile(const char *glsl, bool pixel)
{
	std::string error;
	const auto words = RetailShader::spirvFromGlsl(glsl, pixel, error);
	EXPECT_TRUE(words) << error;
	return words ? *words : std::vector<std::uint32_t>{};
}

const char *VertexWithInputs = R"(#version 450
layout(location = 0) in vec4 position;
layout(location = 3) in vec2 uv;
layout(location = 5) in ivec4 indices;
layout(std140, set = 0, binding = 0) uniform Vertex { vec4 c[4]; } vs;
layout(set = 0, binding = 18) uniform sampler2D heights;
layout(location = 0) out vec4 colour;
void main()
{
	colour = vec4(uv, float(indices.x), 1.0) + textureLod(heights, uv, 0.0);
	gl_Position = position * vs.c[0];
}
)";

const char *VertexWithClip = R"(#version 450
layout(location = 0) in vec4 position;
out gl_PerVertex { vec4 gl_Position; float gl_ClipDistance[6]; };
void main()
{
	gl_Position = position;
	for (int i = 0; i < 6; ++i)
		gl_ClipDistance[i] = position.x;
}
)";

const char *PixelWithTextures = R"(#version 450
layout(location = 0) in vec4 colour;
layout(std140, set = 0, binding = 1) uniform Pixel { vec4 c[2]; } ps;
layout(set = 0, binding = 2) uniform sampler2D base;
layout(set = 0, binding = 4) uniform samplerCube sky;
layout(set = 0, binding = 6) uniform sampler3D volume;
layout(location = 0) out vec4 result;
void main()
{
	result = colour * ps.c[0] + texture(base, colour.xy) + texture(sky, colour.xyz) + texture(volume, colour.xyz);
}
)";

const char *VertexOnlyPosition = R"(#version 450
layout(location = 0) in vec4 position;
layout(location = 1) in vec4 diffuse;
layout(location = 0) out vec4 colour;
void main()
{
	colour = diffuse;
	gl_Position = position;
}
)";

const char *PixelPassThrough = R"(#version 450
layout(location = 0) in vec4 colour;
layout(location = 0) out vec4 result;
void main()
{
	result = colour;
}
)";

const char *PixelConstant = R"(#version 450
layout(location = 0) out vec4 result;
void main()
{
	result = vec4(1.0);
}
)";

const char *VertexPointSized = R"(#version 450
layout(location = 0) in vec4 position;
void main()
{
	gl_PointSize = 1.0;
	gl_Position = position;
}
)";

const char *VertexPositionOnly = R"(#version 450
layout(location = 0) in vec4 position;
void main()
{
	gl_Position = position;
}
)";

const char *PixelUsingTheVertexBinding = R"(#version 450
layout(set = 0, binding = 18) uniform sampler2D wrong;
layout(location = 0) out vec4 result;
void main()
{
	result = texture(wrong, vec2(0.5));
}
)";

TEST(VulkanShaders, ReflectsFloatAndIntegerInputsAndBindings)
{
	const auto words = Compile(VertexWithInputs, false);
	const VulkanShaders::SpirvInterface reflected = VulkanShaders::Reflect(words.data(), words.size());
	ASSERT_TRUE(reflected.valid);
	EXPECT_EQ(reflected.inputs, (1u << 0) | (1u << 3));
	EXPECT_EQ(reflected.integerInputs, 1u << 5);
	EXPECT_FALSE(reflected.clipDistances);
	EXPECT_EQ(reflected.bindings[VulkanShaders::VertexUniformBinding], VulkanShaders::BindingKind::Uniforms);
	EXPECT_EQ(reflected.bindings[VulkanShaders::VertexTextureBinding], VulkanShaders::BindingKind::Texture2D);
	for (std::uint32_t binding = 1; binding < VulkanShaders::VertexTextureBinding; ++binding)
		EXPECT_EQ(reflected.bindings[binding], VulkanShaders::BindingKind::Unused) << binding;
}

TEST(VulkanShaders, ReflectsTextureDimensionsAndClipDistances)
{
	const auto pixel = Compile(PixelWithTextures, true);
	const VulkanShaders::SpirvInterface textures = VulkanShaders::Reflect(pixel.data(), pixel.size());
	ASSERT_TRUE(textures.valid);
	EXPECT_EQ(textures.bindings[VulkanShaders::PixelUniformBinding], VulkanShaders::BindingKind::Uniforms);
	EXPECT_EQ(textures.bindings[2], VulkanShaders::BindingKind::Texture2D);
	EXPECT_EQ(textures.bindings[4], VulkanShaders::BindingKind::Cube);
	EXPECT_EQ(textures.bindings[6], VulkanShaders::BindingKind::Volume);
	EXPECT_EQ(textures.bindings[3], VulkanShaders::BindingKind::Unused);

	const auto clip = Compile(VertexWithClip, false);
	const VulkanShaders::SpirvInterface clipped = VulkanShaders::Reflect(clip.data(), clip.size());
	ASSERT_TRUE(clipped.valid);
	EXPECT_TRUE(clipped.clipDistances);
	EXPECT_EQ(clipped.inputs, 1u);
}

TEST(VulkanShaders, InstanceAndStorageBindingsInSetLayout)
{
	EXPECT_EQ(VulkanShaders::VertexStorageBinding, VulkanShaders::PixelInstanceBinding + 1);
	EXPECT_EQ(VulkanShaders::PixelStorageBinding, VulkanShaders::VertexStorageBinding + StorageSlotCount);
	EXPECT_EQ(VulkanShaders::BindingCount, VulkanShaders::PixelStorageBinding + StorageSlotCount);
	const auto vertex = Compile(R"(#version 450
layout(std140, set = 0, binding = 34) uniform Instances { vec4 regs[4]; } instances;
layout(std430, set = 0, binding = 37) readonly buffer Positions { vec4 values[]; } positions;
void main() { gl_Position = instances.regs[gl_VertexIndex] + positions.values[gl_InstanceIndex]; }
)", false);
	const auto pixel = Compile(R"(#version 450
layout(std140, set = 0, binding = 35) uniform Instances { vec4 regs[4]; } instances;
layout(std430, set = 0, binding = 38) readonly buffer Colours { vec4 values[]; } colours;
layout(location = 0) out vec4 result;
void main() { result = instances.regs[int(gl_FragCoord.x)] + colours.values[0]; }
)", true);
	const auto reflectedVertex = VulkanShaders::Reflect(vertex.data(), vertex.size());
	const auto reflectedPixel = VulkanShaders::Reflect(pixel.data(), pixel.size());
	ASSERT_TRUE(reflectedVertex.valid);
	ASSERT_TRUE(reflectedPixel.valid);
	EXPECT_EQ(reflectedVertex.bindings[VulkanShaders::VertexInstanceBinding],
		VulkanShaders::BindingKind::InstanceUniforms);
	EXPECT_EQ(reflectedPixel.bindings[VulkanShaders::PixelInstanceBinding], VulkanShaders::BindingKind::InstanceUniforms);
	EXPECT_EQ(reflectedVertex.bindings[VulkanShaders::VertexStorageBinding + InstanceStorageSlot], VulkanShaders::BindingKind::Storage);
	EXPECT_EQ(reflectedPixel.bindings[VulkanShaders::PixelStorageBinding + PaletteStorageSlot], VulkanShaders::BindingKind::Storage);
}

TEST(VulkanShaders, RefusesWordsThatAreNotSpirv)
{
	const std::vector<std::uint32_t> words{0x12345678u, 0, 0, 8, 0};
	EXPECT_FALSE(VulkanShaders::Reflect(words.data(), words.size()).valid);
	EXPECT_FALSE(VulkanShaders::Reflect(nullptr, 0).valid);
	auto valid = Compile(VertexOnlyPosition, false);
	valid.resize(valid.size() - 1);
	valid.push_back(0x00ff0000u);
	EXPECT_FALSE(VulkanShaders::Reflect(valid.data(), valid.size()).valid);
}

std::unique_ptr<Device> Make_Device()
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	EXPECT_TRUE(device) << error;
	return device;
}

ShaderId Make_Shader(Device &device, const std::vector<std::uint32_t> &words, ShaderStage stage, std::string *error)
{
	ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = words.data();
	desc.spirvWords = words.size();
	return device.Create_Shader(desc, error);
}

TEST(VulkanShaders, RefusesAShaderThatUsesAnotherStagesBinding)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const auto words = Compile(PixelUsingTheVertexBinding, true);
	std::string error;
	EXPECT_FALSE(Make_Shader(*device, words, ShaderStage::Pixel, &error));
	EXPECT_NE(error.find("binding 18"), std::string::npos) << error;
}

TEST(VulkanShaders, SharesOneModuleBetweenIdenticalShaders)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const auto words = Compile(VertexWithInputs, false);
	std::string error;
	const ShaderId first = Make_Shader(*device, words, ShaderStage::Vertex, &error);
	const ShaderId second = Make_Shader(*device, words, ShaderStage::Vertex, &error);
	ASSERT_TRUE(first) << error;
	ASSERT_TRUE(second) << error;
	EXPECT_NE(first.value, second.value);
	device->Release_Shader(first);
	device->Release_Shader(second);
	device->Release_Shader(second);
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

const std::vector<float> StripQuad{-1, -1, 0, 1, 1, -1, 0, 1, -1, 1, 0, 1, 1, 1, 0, 1};

std::vector<std::uint8_t> Draw_Primitives(Device &device, ShaderId vertex, ShaderId pixel, bool feedDiffuse,
	Topology topology, const std::vector<float> &positions, float clear)
{
	const std::uint8_t diffuse[] = {10, 20, 30, 40, 10, 20, 30, 40, 10, 20, 30, 40, 10, 20, 30, 40};
	BufferDesc positionDesc;
	positionDesc.bytes = std::uint32_t(positions.size() * sizeof(float));
	positionDesc.initialData = positions.data();
	const BufferId positionBuffer = device.Create_Buffer(positionDesc);
	BufferDesc diffuseDesc;
	diffuseDesc.bytes = sizeof(diffuse);
	diffuseDesc.initialData = diffuse;
	const BufferId diffuseBuffer = device.Create_Buffer(diffuseDesc);

	VertexLayoutDesc layout;
	layout.attributes[0] = {0, 0, 0, AttributeFormat::Float4};
	layout.attributeCount = 1;
	layout.streams[0].stride = 16;
	layout.streamCount = 1;
	if (feedDiffuse)
	{
		layout.attributes[1] = {1, 1, 0, AttributeFormat::UByte4Norm};
		layout.attributeCount = 2;
		layout.streams[1].stride = 4;
		layout.streamCount = 2;
	}

	TextureDesc targetDesc;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.width = 4;
	targetDesc.height = 4;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId target = device.Create_Texture(targetDesc);

	PipelineDesc desc;
	desc.vertexShader = vertex;
	desc.pixelShader = pixel;
	desc.vertexLayout = device.Create_Vertex_Layout(layout);
	desc.topology = topology;
	desc.raster.cull = CullMode::None;
	desc.depthStencil.depthTest = false;
	desc.targets.color[0] = PixelFormat::BGRA8;
	desc.targets.colorCount = 1;
	std::string error;
	const PipelineId pipeline = device.Create_Pipeline(desc, &error);
	EXPECT_TRUE(pipeline) << error;
	if (!pipeline || !target)
		return {};

	device.Begin_Frame();
	PassDesc pass;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	for (float &channel : pass.color[0].clearColor)
		channel = clear;
	pass.colorCount = 1;
	device.Begin_Pass(pass);
	device.Set_Pipeline(pipeline);
	const VertexBufferBinding streams[2] = {{positionBuffer, 0}, {diffuseBuffer, 0}};
	device.Set_Vertex_Buffers(0, streams, feedDiffuse ? 2 : 1);
	DrawArguments draw;
	draw.vertexCount = std::uint32_t(positions.size() / 4);
	device.Draw(draw);
	device.End_Pass();
	device.End_Frame();

	TextureRegion region;
	region.width = 4;
	region.height = 4;
	const ReadbackId readback = device.Read_Texture(target, region);
	std::vector<std::uint8_t> pixels(4 * 4 * 4);
	EXPECT_TRUE(readback && Wait(device, readback));
	EXPECT_TRUE(device.Take_Readback(readback, pixels.data(), 16));
	device.Release_Texture(target);
	device.Release_Buffer(positionBuffer);
	device.Release_Buffer(diffuseBuffer);
	return pixels;
}

TEST(VulkanShaders, FeedsAMissingInputZeroZeroZeroOne)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::string error;
	const ShaderId vertex = Make_Shader(*device, Compile(VertexOnlyPosition, false), ShaderStage::Vertex, &error);
	const ShaderId pixel = Make_Shader(*device, Compile(PixelPassThrough, true), ShaderStage::Pixel, &error);
	ASSERT_TRUE(vertex && pixel) << error;

	const auto missing = Draw_Primitives(*device, vertex, pixel, false, Topology::TriangleStrip, StripQuad, 1.0f);
	ASSERT_EQ(missing.size(), 64u);
	for (std::size_t i = 0; i < 16; ++i)
	{
		EXPECT_EQ(missing[i * 4 + 0], 0) << "pixel " << i;
		EXPECT_EQ(missing[i * 4 + 1], 0) << "pixel " << i;
		EXPECT_EQ(missing[i * 4 + 2], 0) << "pixel " << i;
		EXPECT_EQ(missing[i * 4 + 3], 255) << "pixel " << i;
	}

	const auto fed = Draw_Primitives(*device, vertex, pixel, true, Topology::TriangleStrip, StripQuad, 1.0f);
	ASSERT_EQ(fed.size(), 64u);
	for (std::size_t i = 0; i < 16; ++i)
	{
		EXPECT_EQ(fed[i * 4 + 0], 30) << "pixel " << i;
		EXPECT_EQ(fed[i * 4 + 1], 20) << "pixel " << i;
		EXPECT_EQ(fed[i * 4 + 2], 10) << "pixel " << i;
		EXPECT_EQ(fed[i * 4 + 3], 40) << "pixel " << i;
	}
}

TEST(VulkanShaders, CreatesAClipDistancePipelineWhenTheDeviceOffersIt)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::string error;
	const ShaderId vertex = Make_Shader(*device, Compile(VertexWithClip, false), ShaderStage::Vertex, &error);
	ASSERT_TRUE(vertex) << error;
	const ShaderId pixel = Make_Shader(*device, Compile(PixelConstant, true), ShaderStage::Pixel, &error);
	ASSERT_TRUE(pixel) << error;
	VertexLayoutDesc layout;
	layout.attributes[0] = {0, 0, 0, AttributeFormat::Float4};
	layout.attributeCount = 1;
	layout.streams[0].stride = 16;
	layout.streamCount = 1;
	PipelineDesc desc;
	desc.vertexShader = vertex;
	desc.pixelShader = pixel;
	desc.vertexLayout = device->Create_Vertex_Layout(layout);
	desc.targets.color[0] = PixelFormat::BGRA8;
	desc.targets.colorCount = 1;
	desc.targets.depth = PixelFormat::Depth24Stencil8;
	desc.depthStencil.stencilTest = true;
	EXPECT_TRUE(device->Create_Pipeline(desc, &error)) << error;
	EXPECT_EQ(device->Pipeline_Cache_Size(), 1u);
}

TEST(VulkanShaders, ReflectsWhetherTheVertexShaderWritesPointSize)
{
	const auto sized = Compile(VertexPointSized, false);
	const auto plain = Compile(VertexPositionOnly, false);
	EXPECT_TRUE(VulkanShaders::Reflect(sized.data(), sized.size()).pointSize);
	EXPECT_FALSE(VulkanShaders::Reflect(plain.data(), plain.size()).pointSize);
}

void Expect_Only_Lit(const std::vector<std::uint8_t> &pixels, std::size_t lit)
{
	ASSERT_EQ(pixels.size(), 64u);
	for (std::size_t i = 0; i < 16; ++i)
		for (std::size_t channel = 0; channel < 4; ++channel)
			EXPECT_EQ(pixels[i * 4 + channel], i == lit ? 255 : 0) << "pixel " << i << " channel " << channel;
}

TEST(VulkanShaders, DrawsAPointListOnePixelPerPoint)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::string error;
	const ShaderId vertex = Make_Shader(*device, Compile(VertexPointSized, false), ShaderStage::Vertex, &error);
	const ShaderId pixel = Make_Shader(*device, Compile(PixelConstant, true), ShaderStage::Pixel, &error);
	ASSERT_TRUE(vertex && pixel) << error;
	const std::vector<float> point{-0.25f, 0.25f, 0.0f, 1.0f};
	Expect_Only_Lit(Draw_Primitives(*device, vertex, pixel, false, Topology::PointList, point, 0.0f), 5);
}

TEST(VulkanShaders, DrawsPointsWithoutPointSizeOnlyWithTheDefaultSize)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::string error;
	const ShaderId vertex = Make_Shader(*device, Compile(VertexPositionOnly, false), ShaderStage::Vertex, &error);
	const ShaderId pixel = Make_Shader(*device, Compile(PixelConstant, true), ShaderStage::Pixel, &error);
	ASSERT_TRUE(vertex && pixel) << error;
	PipelineDesc desc;
	desc.vertexShader = vertex;
	desc.pixelShader = pixel;
	desc.topology = Topology::PointList;
	desc.targets.color[0] = PixelFormat::BGRA8;
	desc.targets.colorCount = 1;
	if (device->Create_Pipeline(desc, &error))
	{
		const std::vector<float> point{0.25f, -0.25f, 0.0f, 1.0f};
		Expect_Only_Lit(Draw_Primitives(*device, vertex, pixel, false, Topology::PointList, point, 0.0f), 10);
	}
	else
		EXPECT_NE(error.find("PointSize"), std::string::npos) << error;
}

TEST(VulkanShaders, DrawsATriangleFanOverTheWholeTarget)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::string error;
	const ShaderId vertex = Make_Shader(*device, Compile(VertexPositionOnly, false), ShaderStage::Vertex, &error);
	const ShaderId pixel = Make_Shader(*device, Compile(PixelConstant, true), ShaderStage::Pixel, &error);
	ASSERT_TRUE(vertex && pixel) << error;
	const std::vector<float> fan{-1, -1, 0, 1, 1, -1, 0, 1, 1, 1, 0, 1, -1, 1, 0, 1};
	const auto pixels = Draw_Primitives(*device, vertex, pixel, false, Topology::TriangleFan, fan, 0.0f);
	ASSERT_EQ(pixels.size(), 64u);
	for (std::size_t i = 0; i < pixels.size(); ++i)
		EXPECT_EQ(pixels[i], 255) << "byte " << i;
}

TEST(VulkanShaders, RefusesTexturesOutsideTheInterfaceSlotMask)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const auto words = Compile(PixelWithTextures, true);
	ShaderDesc desc;
	desc.stage = ShaderStage::Pixel;
	desc.spirv = words.data();
	desc.spirvWords = words.size();
	const std::uint32_t narrow = (1u << 0) | (1u << 2);
	const std::uint32_t wide = narrow | (1u << 4);
	for (const std::uint32_t mask : {narrow, wide, narrow})
	{
		desc.textureSlotMask = mask;
		std::string error;
		const ShaderId shader = device->Create_Shader(desc, &error);
		if (mask == wide)
			EXPECT_TRUE(shader) << error;
		else
		{
			EXPECT_FALSE(shader);
			EXPECT_NE(error.find("outside its interface"), std::string::npos) << error;
		}
	}
}

const char *VertexWithClipDistance = R"(#version 450
layout(std140, set = 0, binding = 0) uniform ClipDistances
{
	vec4 distances;
} u;
void main()
{
	const vec2 corners[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
	gl_Position = vec4(corners[gl_VertexIndex], 0.5, 1.0);
	gl_ClipDistance[0] = u.distances[gl_VertexIndex];
}
)";

std::uint32_t Covered_Clip_Pixels(Device &device, const float (&distances)[3])
{
	std::string error;
	const ShaderId vertex = Make_Shader(device, Compile(VertexWithClipDistance, false), ShaderStage::Vertex, &error);
	const ShaderId pixel = Make_Shader(device, Compile(PixelConstant, true), ShaderStage::Pixel, &error);
	EXPECT_TRUE(vertex && pixel) << error;
	if (!vertex || !pixel)
		return 0;
	TextureDesc targetDesc;
	targetDesc.format = PixelFormat::RGBA8;
	targetDesc.width = 4;
	targetDesc.height = 4;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId target = device.Create_Texture(targetDesc);
	EXPECT_TRUE(target);
	PipelineDesc desc;
	desc.vertexShader = vertex;
	desc.pixelShader = pixel;
	desc.raster.cull = CullMode::None;
	desc.targets.colorCount = 1;
	desc.targets.color[0] = PixelFormat::RGBA8;
	const PipelineId pipeline = device.Create_Pipeline(desc, &error);
	EXPECT_TRUE(pipeline) << error;
	if (!pipeline)
		return 0;

	device.Begin_Frame();
	const auto ubo = device.Allocate_Transient(BufferUsage::Uniform, 16);
	const float payload[4] = {distances[0], distances[1], distances[2], 0.0f};
	std::memcpy(ubo.cpu, payload, sizeof(payload));
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device.Begin_Pass(pass);
	device.Set_Viewport({0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 1.0f});
	device.Set_Pipeline(pipeline);
	device.Set_Uniforms(ShaderStage::Vertex, {ubo.buffer, ubo.offset, sizeof(payload)});
	device.Draw({3});
	device.End_Pass();
	device.End_Frame();

	const ReadbackId read = device.Read_Texture(target, {.width = 4, .height = 4});
	EXPECT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(read) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint32_t> pixels(16, 0);
	EXPECT_TRUE(device.Take_Readback(read, pixels.data(), 16));
	device.Release_Texture(target);
	std::uint32_t covered = 0;
	for (std::uint32_t px : pixels)
		covered += px != 0 ? 1u : 0u;
	return covered;
}

TEST(VulkanClip, ZeroDistanceDoesNotClip)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	EXPECT_EQ(Covered_Clip_Pixels(*device, {0.0f, 0.0f, 0.0f}), 16u);
}

TEST(VulkanClip, NegativeDistanceClips)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	EXPECT_EQ(Covered_Clip_Pixels(*device, {-1.0f, -1.0f, -1.0f}), 0u);
}

TEST(VulkanClip, VertexOnThePlaneKeepsTheTriangle)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	EXPECT_EQ(Covered_Clip_Pixels(*device, {0.0f, 1.0f, 1.0f}), 16u);
}
}
