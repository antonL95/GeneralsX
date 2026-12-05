#include "W3DDevice/GameClient/W3DLayerPost.h"

#include "RetailShader/HandWritten.h"
#include "WW3D2/RenderDevice.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#define RENDER_TEST_BACKEND_NAME "metal"
#endif

namespace
{

using namespace Render;

constexpr Backend TestedBackend = Backend::RENDER_TEST_BACKEND;

std::unique_ptr<Device> Make_Device()
{
	std::string error;
	auto device = Create_Offscreen_Device(TestedBackend, &error);
	EXPECT_TRUE(device) << error;
	return device;
}

bool Backend_Has_Shaders(W3DLayerPost &post, std::string &error)
{
	if (post.Build_Pipelines(&error))
		return true;
	if (TestedBackend == Backend::Vulkan && error.find("once chunk 3 lands") != std::string::npos)
		return false;
	EXPECT_TRUE(false) << error;
	return false;
}

bool Wait_Readback(Device &device, ReadbackId readback)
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

std::vector<std::uint8_t> Read_BGRA(Device &device, TextureId texture, std::uint32_t width, std::uint32_t height)
{
	TextureRegion region;
	region.width = width;
	region.height = height;
	const ReadbackId readback = device.Read_Texture(texture, region);
	EXPECT_TRUE(readback);
	if (!readback)
		return {};
	EXPECT_TRUE(Wait_Readback(device, readback));
	std::vector<std::uint8_t> pixels(std::size_t(width) * height * 4);
	EXPECT_TRUE(device.Take_Readback(readback, pixels.data(), width * 4));
	return pixels;
}

TextureId Upload_BGRA(Device &device, std::uint32_t width, std::uint32_t height, const std::vector<std::uint8_t> &pixels,
	const char *label)
{
	TextureDesc desc;
	desc.format = PixelFormat::BGRA8;
	desc.width = width;
	desc.height = height;
	desc.usage = TextureUsage::Sampled | TextureUsage::CopySource | TextureUsage::CopyDestination;
	desc.label = label;
	const TextureId texture = device.Create_Texture(desc);
	EXPECT_TRUE(texture);
	TextureRegion region;
	region.width = width;
	region.height = height;
	device.Upload_Texture(texture, region, pixels.data(), width * 4, width * height * 4);
	return texture;
}

std::vector<std::uint8_t> Pattern_BGRA(std::uint32_t width, std::uint32_t height)
{
	std::vector<std::uint8_t> pixels(std::size_t(width) * height * 4);
	for (std::uint32_t y = 0; y < height; ++y)
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::size_t i = (std::size_t(y) * width + x) * 4;
			pixels[i + 0] = static_cast<std::uint8_t>(17 + x * 31 + y * 13);
			pixels[i + 1] = static_cast<std::uint8_t>(240 - x * 29 - y * 7);
			pixels[i + 2] = static_cast<std::uint8_t>(33 + x * 23 + y * 41);
			pixels[i + 3] = static_cast<std::uint8_t>(200 + ((x + y) % 55));
		}
	return pixels;
}

ShaderId Create_Post_Shader(Device &device, const RetailShader::Translation &translation, const char *label,
	std::uint32_t &uniformBytes)
{
	std::vector<std::uint32_t> spirv = translation.spirv;
	if (spirv.empty())
	{
		const auto words = RetailShader::handWrittenSpirv(translation.text);
		EXPECT_TRUE(words.has_value());
		if (!words)
			return {};
		spirv = *words;
	}
	ShaderDesc desc;
	desc.stage = translation.interface.pixel ? ShaderStage::Pixel : ShaderStage::Vertex;
	desc.spirv = spirv.data();
	desc.spirvWords = spirv.size();
	desc.entryPoint = translation.entry.c_str();
	desc.floatRegisters = translation.interface.floatConstantsUsed;
	desc.intRegisters = translation.interface.intConstantsUsed;
	desc.boolRegisters = translation.interface.boolConstantsUsed;
	desc.textureSlotMask = RetailShader::textureSlotMask(translation.interface);
	desc.sourceHash = RetailShader::glslTextHash(translation.text);
	desc.label = label;
	uniformBytes = Uniform_Block_Bytes(desc);
	std::string error;
	const ShaderId id = device.Create_Shader(desc, &error);
	EXPECT_TRUE(id) << error;
	return id;
}

RetailShader::Translation Find_Post_Pixel(const char *name)
{
	for (const auto &entry : RetailShader::handWrittenShaders())
		if (entry.name == name)
			return entry.translation;
	return {};
}

TEST(RenderPostChain, DefaultOffReturnsSceneUntouched)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const auto source = Pattern_BGRA(8, 6);
	const TextureId scene = Upload_BGRA(*device, 8, 6, source, "post default scene");
	W3DLayerPost post(*device);
	post.Resize(8, 6, 0);
	device->Begin_Frame();
	const TextureId output = post.Apply(scene, W3DLayerPostSettings{});
	device->End_Frame();
	EXPECT_EQ(output.value, scene.value);
	EXPECT_EQ(post.Counts().targets, 0u);
	EXPECT_EQ(post.Counts().bytes, 0u);
	EXPECT_EQ(device->Last_Frame_Stats().draws, 0u);
	device->Release_Texture(scene);
}

TEST(RenderPostChain, BuildsAllPostPipelines)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;
	EXPECT_TRUE(post.Build_Pipelines(&error)) << error;
}

TEST(RenderPostChain, CopyPassIsTexelExact)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	constexpr std::uint32_t width = 8;
	constexpr std::uint32_t height = 6;
	const auto source = Pattern_BGRA(width, height);
	const TextureId scene = Upload_BGRA(*device, width, height, source, "post copy scene");
	post.Resize(static_cast<int>(width), static_cast<int>(height), 0);

	W3DLayerPostSettings settings;
	settings.enabled = true;
	settings.copy = true;

	device->Begin_Frame();
	const TextureId output = post.Apply(scene, settings);
	ASSERT_TRUE(output);
	EXPECT_NE(output.value, scene.value);
	TextureRegion region;
	region.width = width;
	region.height = height;
	const ReadbackId readback = device->Read_Texture(output, region);
	ASSERT_TRUE(readback);
	device->End_Frame();

	ASSERT_TRUE(Wait_Readback(*device, readback));
	std::vector<std::uint8_t> pixels(std::size_t(width) * height * 4);
	ASSERT_TRUE(device->Take_Readback(readback, pixels.data(), width * 4));
	for (std::size_t i = 0; i < pixels.size(); ++i)
		EXPECT_EQ(pixels[i], source[i]) << "byte " << i;

	device->Release_Texture(scene);
}

TEST(RenderPostChain, CopyPassWithoutHalfPixelShiftDriftsAtPixelOneZero)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	constexpr std::uint32_t width = 8;
	constexpr std::uint32_t height = 6;
	const auto source = Pattern_BGRA(width, height);
	const TextureId scene = Upload_BGRA(*device, width, height, source, "post drift scene");

	TextureDesc targetDesc;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.width = width;
	targetDesc.height = height;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	targetDesc.label = "post drift target";
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);

	std::uint32_t vsBytes = 0;
	std::uint32_t psBytes = 0;
	const ShaderId vs = Create_Post_Shader(*device, RetailShader::postQuadVertex(), "drift vs", vsBytes);
	const ShaderId ps = Create_Post_Shader(*device, Find_Post_Pixel("PostCopy"), "drift ps", psBytes);
	ASSERT_TRUE(vs);
	ASSERT_TRUE(ps);

	PipelineDesc pipeDesc;
	pipeDesc.vertexShader = vs;
	pipeDesc.pixelShader = ps;
	pipeDesc.vertexLayout = device->Create_Vertex_Layout(VertexLayoutDesc{});
	pipeDesc.raster.cull = CullMode::None;
	pipeDesc.depthStencil.depthTest = false;
	pipeDesc.depthStencil.depthWrite = false;
	pipeDesc.targets.colorCount = 1;
	pipeDesc.targets.color[0] = PixelFormat::BGRA8;
	pipeDesc.label = "post drift copy";
	const PipelineId pipeline = device->Create_Pipeline(pipeDesc, &error);
	ASSERT_TRUE(pipeline) << error;

	SamplerDesc samplerDesc;
	samplerDesc.addressU = AddressMode::Clamp;
	samplerDesc.addressV = AddressMode::Clamp;
	samplerDesc.mipFilter = MipFilter::None;
	const SamplerId sampler = device->Create_Sampler(samplerDesc);

	device->Begin_Frame();
	const TransientAllocation vsAlloc = device->Allocate_Transient(BufferUsage::Uniform, vsBytes);
	const TransientAllocation psAlloc = device->Allocate_Transient(BufferUsage::Uniform, psBytes);
	ASSERT_TRUE(vsAlloc);
	ASSERT_TRUE(psAlloc);
	std::memset(vsAlloc.cpu, 0, vsBytes);
	std::memset(psAlloc.cpu, 0, psBytes);

	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device->Begin_Pass(pass);
	device->Set_Pipeline(pipeline);
	device->Set_Viewport({-1.0f, -1.0f, static_cast<float>(width + 2), static_cast<float>(height + 2), 0.0f, 1.0f});
	device->Set_Scissor({0, 0, width, height});
	device->Set_Uniforms(ShaderStage::Vertex, {vsAlloc.buffer, vsAlloc.offset, vsBytes});
	device->Set_Uniforms(ShaderStage::Pixel, {psAlloc.buffer, psAlloc.offset, psBytes});
	const TextureBinding binding{scene, sampler};
	device->Set_Textures(ShaderStage::Pixel, 0, &binding, 1);
	DrawArguments draw;
	draw.vertexCount = 3;
	device->Draw(draw);
	device->End_Pass();
	device->End_Frame();

	const auto pixels = Read_BGRA(*device, target, width, height);
	const std::size_t pixel10 = 1 * 4;
	const bool differs = pixels[pixel10 + 0] != source[pixel10 + 0] || pixels[pixel10 + 1] != source[pixel10 + 1] ||
		pixels[pixel10 + 2] != source[pixel10 + 2];
	EXPECT_TRUE(differs);

	device->Release_Shader(ps);
	device->Release_Shader(vs);
	device->Release_Texture(target);
	device->Release_Texture(scene);
}

TEST(RenderPostChain, ResolvePartBHalfCoveredEdgeAveragesSamples)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	if ((device->Caps().sampleCountMask & 4u) == 0)
		GTEST_SKIP() << "4x MSAA not supported";
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	constexpr std::uint32_t width = 8;
	constexpr std::uint32_t height = 8;

	const std::vector<std::uint8_t> white = {255, 255, 255, 255};
	const TextureId whiteTex = Upload_BGRA(*device, 1, 1, white, "resolve white");

	TextureDesc msaaDesc;
	msaaDesc.format = PixelFormat::BGRA8;
	msaaDesc.width = width;
	msaaDesc.height = height;
	msaaDesc.samples = 4;
	msaaDesc.usage = TextureUsage::ColorTarget;
	msaaDesc.label = "resolve msaa 4x";
	const TextureId msaa = device->Create_Texture(msaaDesc);
	ASSERT_TRUE(msaa);

	TextureDesc resolvedDesc;
	resolvedDesc.format = PixelFormat::BGRA8;
	resolvedDesc.width = width;
	resolvedDesc.height = height;
	resolvedDesc.samples = 1;
	resolvedDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	resolvedDesc.label = "resolve target";
	const TextureId resolved = device->Create_Texture(resolvedDesc);
	ASSERT_TRUE(resolved);

	std::uint32_t vsBytes = 0;
	std::uint32_t psBytes = 0;
	const ShaderId vs = Create_Post_Shader(*device, RetailShader::postQuadVertex(), "resolve vs", vsBytes);
	const ShaderId ps = Create_Post_Shader(*device, Find_Post_Pixel("PostCopy"), "resolve ps", psBytes);
	ASSERT_TRUE(vs);
	ASSERT_TRUE(ps);

	PipelineDesc pipeDesc;
	pipeDesc.vertexShader = vs;
	pipeDesc.pixelShader = ps;
	pipeDesc.vertexLayout = device->Create_Vertex_Layout(VertexLayoutDesc{});
	pipeDesc.raster.cull = CullMode::None;
	pipeDesc.depthStencil.depthTest = false;
	pipeDesc.depthStencil.depthWrite = false;
	pipeDesc.targets.colorCount = 1;
	pipeDesc.targets.color[0] = PixelFormat::BGRA8;
	pipeDesc.targets.samples = 4;
	pipeDesc.label = "resolve 4x half cover";
	const PipelineId pipeline = device->Create_Pipeline(pipeDesc, &error);
	ASSERT_TRUE(pipeline) << error;

	SamplerDesc samplerDesc;
	samplerDesc.addressU = AddressMode::Clamp;
	samplerDesc.addressV = AddressMode::Clamp;
	samplerDesc.mipFilter = MipFilter::None;
	const SamplerId sampler = device->Create_Sampler(samplerDesc);

	device->Begin_Frame();
	const TransientAllocation vsAlloc = device->Allocate_Transient(BufferUsage::Uniform, vsBytes);
	const TransientAllocation psAlloc = device->Allocate_Transient(BufferUsage::Uniform, psBytes);
	ASSERT_TRUE(vsAlloc);
	ASSERT_TRUE(psAlloc);
	std::memset(vsAlloc.cpu, 0, vsBytes);
	std::memset(psAlloc.cpu, 0, psBytes);
	auto *vsFloats = static_cast<float *>(vsAlloc.cpu);
	vsFloats[RetailShader::postQuadShiftRegister * 4 + 0] = -1.0f;
	vsFloats[RetailShader::postQuadShiftRegister * 4 + 1] = 0.0f;

	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = msaa;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::DontCare;
	pass.color[0].clearColor[0] = 0.0f;
	pass.color[0].clearColor[1] = 0.0f;
	pass.color[0].clearColor[2] = 0.0f;
	pass.color[0].clearColor[3] = 1.0f;
	pass.color[0].resolveTarget = resolved;
	pass.label = "resolve part b";

	device->Begin_Pass(pass);
	device->Set_Pipeline(pipeline);
	device->Set_Viewport({-1.0f, -1.0f, static_cast<float>(width + 2), static_cast<float>(height + 2), 0.0f, 1.0f});
	device->Set_Scissor({0, 0, width, height});
	device->Set_Uniforms(ShaderStage::Vertex, {vsAlloc.buffer, vsAlloc.offset, vsBytes});
	device->Set_Uniforms(ShaderStage::Pixel, {psAlloc.buffer, psAlloc.offset, psBytes});
	const TextureBinding binding{whiteTex, sampler};
	device->Set_Textures(ShaderStage::Pixel, 0, &binding, 1);
	DrawArguments draw;
	draw.vertexCount = 3;
	device->Draw(draw);
	device->End_Pass();
	device->End_Frame();

	const auto pixels = Read_BGRA(*device, resolved, width, height);
	for (std::uint32_t y = 0; y < height; ++y)
	{
		for (std::uint32_t x = 0; x < 4; ++x)
			EXPECT_EQ(pixels[(y * width + x) * 4 + 0], 0u) << "left (" << x << "," << y << ")";
		const std::uint8_t edge = pixels[(y * width + 4) * 4 + 0];
		EXPECT_GT(edge, 32u) << "edge (4," << y << ")";
		EXPECT_LT(edge, 224u) << "edge (4," << y << ")";
		for (std::uint32_t x = 5; x < width; ++x)
			EXPECT_EQ(pixels[(y * width + x) * 4 + 0], 255u) << "right (" << x << "," << y << ")";
	}

	device->Release_Shader(ps);
	device->Release_Shader(vs);
	device->Release_Texture(resolved);
	device->Release_Texture(msaa);
	device->Release_Texture(whiteTex);
}

}
