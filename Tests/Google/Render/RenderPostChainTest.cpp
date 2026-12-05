#include "W3DDevice/GameClient/W3DLayerPost.h"

#include "RetailShader/HandWritten.h"
#include "WW3D2/RenderDevice.h"
#include "WW3D2/retailfx.h"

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
	desc.stage = translation.shaderInterface.pixel ? ShaderStage::Pixel : ShaderStage::Vertex;
	desc.spirv = spirv.data();
	desc.spirvWords = spirv.size();
	desc.entryPoint = translation.entry.c_str();
	desc.floatRegisters = translation.shaderInterface.floatConstantsUsed;
	desc.intRegisters = translation.shaderInterface.intConstantsUsed;
	desc.boolRegisters = translation.shaderInterface.boolConstantsUsed;
	desc.textureSlotMask = RetailShader::textureSlotMask(translation.shaderInterface);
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

using Float4 = std::array<float, 4>;

float Clamp01(float value)
{
	return std::clamp(value, 0.0f, 1.0f);
}

std::uint8_t To_Byte(float value)
{
	return static_cast<std::uint8_t>(std::lround(Clamp01(value) * 255.0f));
}

Float4 Read_Texel_RGBA(const std::vector<std::uint8_t> &bgra, std::uint32_t width, int x, int y)
{
	const std::size_t i = (static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)) * 4;
	return {
		bgra[i + 2] / 255.0f,
		bgra[i + 1] / 255.0f,
		bgra[i + 0] / 255.0f,
		bgra[i + 3] / 255.0f
	};
}

Float4 Sample_Linear_Clamp(const std::vector<std::uint8_t> &bgra, std::uint32_t width, std::uint32_t height, float u, float v)
{
	const float fx = std::clamp(u * static_cast<float>(width) - 0.5f, 0.0f, static_cast<float>(width - 1));
	const float fy = std::clamp(v * static_cast<float>(height) - 0.5f, 0.0f, static_cast<float>(height - 1));
	const int x0 = static_cast<int>(std::floor(fx));
	const int y0 = static_cast<int>(std::floor(fy));
	const int x1 = std::min(x0 + 1, static_cast<int>(width - 1));
	const int y1 = std::min(y0 + 1, static_cast<int>(height - 1));
	const float tx = fx - static_cast<float>(x0);
	const float ty = fy - static_cast<float>(y0);
	const Float4 c00 = Read_Texel_RGBA(bgra, width, x0, y0);
	const Float4 c10 = Read_Texel_RGBA(bgra, width, x1, y0);
	const Float4 c01 = Read_Texel_RGBA(bgra, width, x0, y1);
	const Float4 c11 = Read_Texel_RGBA(bgra, width, x1, y1);
	Float4 out{};
	for (int ch = 0; ch < 4; ++ch)
	{
		const float top = c00[ch] + (c10[ch] - c00[ch]) * tx;
		const float bottom = c01[ch] + (c11[ch] - c01[ch]) * tx;
		out[ch] = top + (bottom - top) * ty;
	}
	return out;
}

void Store_BGRA(std::vector<std::uint8_t> &bgra, std::uint32_t width, std::uint32_t x, std::uint32_t y, const Float4 &rgba)
{
	const std::size_t i = (std::size_t(y) * width + x) * 4;
	bgra[i + 0] = To_Byte(rgba[2]);
	bgra[i + 1] = To_Byte(rgba[1]);
	bgra[i + 2] = To_Byte(rgba[0]);
	bgra[i + 3] = To_Byte(rgba[3]);
}

std::vector<std::uint8_t> High_Contrast_Scene(std::uint32_t width, std::uint32_t height)
{
	std::vector<std::uint8_t> pixels(std::size_t(width) * height * 4, 0);
	for (std::uint32_t y = 0; y < height; ++y)
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const bool brightBlock = x >= width / 4 && x < width / 2 && y >= height / 4 && y < height / 2;
			const bool diagonalBright = x + y >= width;
			Float4 rgba = {0.12f, 0.16f, 0.22f, 0.90f};
			if (brightBlock)
				rgba = {1.0f, 0.96f, 0.88f, 1.0f};
			else if (diagonalBright)
				rgba = {0.65f, 0.55f, 0.45f, 0.95f};
			Store_BGRA(pixels, width, x, y, rgba);
		}
	return pixels;
}

std::vector<std::uint8_t> Cpu_Bloom_Extract(const std::vector<std::uint8_t> &scene, std::uint32_t srcW, std::uint32_t srcH,
	std::uint32_t dstW, std::uint32_t dstH)
{
	std::vector<std::uint8_t> out(std::size_t(dstW) * dstH * 4, 0);
	for (std::uint32_t y = 0; y < dstH; ++y)
		for (std::uint32_t x = 0; x < dstW; ++x)
		{
			const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(dstW);
			const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(dstH);
			const Float4 t0 = Sample_Linear_Clamp(scene, srcW, srcH, u, v);
			const float lum = t0[0] * 0.299f + t0[1] * 0.587f + t0[2] * 0.114f;
			const float excess = Clamp01(lum - 0.70f);
			Store_BGRA(out, dstW, x, y, {t0[0] * excess, t0[1] * excess, t0[2] * excess, 1.0f});
		}
	return out;
}

std::vector<std::uint8_t> Cpu_Blur_4Tap(const std::vector<std::uint8_t> &src, std::uint32_t width, std::uint32_t height,
	float offsetU, float offsetV)
{
	std::vector<std::uint8_t> out(std::size_t(width) * height * 4, 0);
	const float factors[4] = {-1.5f, -0.5f, 0.5f, 1.5f};
	for (std::uint32_t y = 0; y < height; ++y)
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
			const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
			Float4 sum = {0.0f, 0.0f, 0.0f, 0.0f};
			for (float factor : factors)
			{
				const Float4 sample = Sample_Linear_Clamp(src, width, height, u + factor * offsetU, v + factor * offsetV);
				for (int ch = 0; ch < 4; ++ch)
					sum[ch] += sample[ch];
			}
			for (int ch = 0; ch < 4; ++ch)
				sum[ch] *= 0.25f;
			Store_BGRA(out, width, x, y, sum);
		}
	return out;
}

std::vector<std::uint8_t> Cpu_Composite(const std::vector<std::uint8_t> &scene, const std::vector<std::uint8_t> &bloom,
	std::uint32_t width, std::uint32_t height, std::uint32_t bloomW, std::uint32_t bloomH, bool doBloom, bool doHdr)
{
	std::vector<std::uint8_t> out(std::size_t(width) * height * 4, 0);
	for (std::uint32_t y = 0; y < height; ++y)
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
			const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
			const Float4 t0 = Sample_Linear_Clamp(scene, width, height, u, v);
			Float4 rgba = t0;
			if (doBloom)
			{
				const Float4 t1 = Sample_Linear_Clamp(bloom, bloomW, bloomH, u, v);
				for (int ch = 0; ch < 3; ++ch)
					rgba[ch] = t1[ch] * 0.65f + t0[ch];
				if (doHdr)
					for (int ch = 0; ch < 3; ++ch)
						rgba[ch] = rgba[ch] * (1.0f - rgba[ch] * 0.20f);
				else
					for (int ch = 0; ch < 3; ++ch)
						rgba[ch] = Clamp01(rgba[ch]);
			}
			else if (doHdr)
			{
				for (int ch = 0; ch < 3; ++ch)
					rgba[ch] = t0[ch] * (1.0f - t0[ch] * 0.20f);
			}
			Store_BGRA(out, width, x, y, rgba);
		}
	return out;
}

std::vector<std::uint8_t> Cpu_Fxaa(const std::vector<std::uint8_t> &src, std::uint32_t width, std::uint32_t height)
{
	std::vector<std::uint8_t> out(std::size_t(width) * height * 4, 0);
	const float offsetU = 1.0f / static_cast<float>(width);
	const float offsetV = 1.0f / static_cast<float>(height);
	for (std::uint32_t y = 0; y < height; ++y)
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
			const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
			const Float4 t0 = Sample_Linear_Clamp(src, width, height, u - 1.5f * offsetU, v - 1.5f * offsetV);
			const Float4 t1 = Sample_Linear_Clamp(src, width, height, u - 0.5f * offsetU, v - 0.5f * offsetV);
			const Float4 t2 = Sample_Linear_Clamp(src, width, height, u + 0.5f * offsetU, v + 0.5f * offsetV);
			const Float4 t3 = Sample_Linear_Clamp(src, width, height, u + 1.5f * offsetU, v + 1.5f * offsetV);
			const float edge = (t1[0] - t3[0]) * 0.299f + (t1[1] - t3[1]) * 0.587f + (t1[2] - t3[2]) * 0.114f;
			Float4 rgba = t0;
			for (int ch = 0; ch < 3; ++ch)
			{
				const float avg = (t1[ch] + t2[ch] + t3[ch]) * (1.0f / 3.0f);
				rgba[ch] = t0[ch] + edge * (avg - t0[ch]);
			}
			Store_BGRA(out, width, x, y, rgba);
		}
	return out;
}

std::vector<std::uint8_t> Cpu_Post_Chain(const std::vector<std::uint8_t> &scene, std::uint32_t width, std::uint32_t height,
	bool doBloom, bool doHdr, bool doFxaa)
{
	std::vector<std::uint8_t> current = scene;
	const std::uint32_t bloomW = std::max(1u, width / 4);
	const std::uint32_t bloomH = std::max(1u, height / 4);
	std::vector<std::uint8_t> bloom;
	if (doBloom)
	{
		bloom = Cpu_Bloom_Extract(current, width, height, bloomW, bloomH);
		bloom = Cpu_Blur_4Tap(bloom, bloomW, bloomH, 1.5f / static_cast<float>(bloomW), 0.0f);
		bloom = Cpu_Blur_4Tap(bloom, bloomW, bloomH, 0.0f, 1.5f / static_cast<float>(bloomH));
	}
	if (doBloom || doHdr)
		current = Cpu_Composite(current, bloom, width, height, bloomW, bloomH, doBloom, doHdr);
	if (doFxaa)
		current = Cpu_Fxaa(current, width, height);
	return current;
}

void Expect_Images_Near(const std::vector<std::uint8_t> &actual, const std::vector<std::uint8_t> &expected, int tolerance,
	const char *label)
{
	ASSERT_EQ(actual.size(), expected.size()) << label;
	for (std::size_t i = 0; i < actual.size(); ++i)
		EXPECT_NEAR(static_cast<int>(actual[i]), static_cast<int>(expected[i]), tolerance) << label << " byte " << i;
}

TEST(RenderPostChain, BloomExtractAndBlurMatchesCpuReference)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	constexpr std::uint32_t width = 16;
	constexpr std::uint32_t height = 16;
	constexpr std::uint32_t bloomW = 4;
	constexpr std::uint32_t bloomH = 4;
	const auto scenePixels = High_Contrast_Scene(width, height);
	const TextureId scene = Upload_BGRA(*device, width, height, scenePixels, "bloom ref scene");
	post.Resize(static_cast<int>(width), static_cast<int>(height), 0);

	W3DLayerPostSettings settings;
	settings.enabled = true;
	settings.bloom = true;

	device->Begin_Frame();
	const TextureId output = post.Apply(scene, settings);
	ASSERT_TRUE(output);
	const TextureId bloomTex = post.Bloom_Target();
	ASSERT_TRUE(bloomTex);
	TextureRegion region;
	region.width = bloomW;
	region.height = bloomH;
	const ReadbackId readback = device->Read_Texture(bloomTex, region);
	ASSERT_TRUE(readback);
	device->End_Frame();

	ASSERT_TRUE(Wait_Readback(*device, readback));
	std::vector<std::uint8_t> actual(bloomW * bloomH * 4);
	ASSERT_TRUE(device->Take_Readback(readback, actual.data(), bloomW * 4));

	auto expected = Cpu_Bloom_Extract(scenePixels, width, height, bloomW, bloomH);
	expected = Cpu_Blur_4Tap(expected, bloomW, bloomH, 1.5f / static_cast<float>(bloomW), 0.0f);
	expected = Cpu_Blur_4Tap(expected, bloomW, bloomH, 0.0f, 1.5f / static_cast<float>(bloomH));
	Expect_Images_Near(actual, expected, 2, "bloom target");

	const std::size_t neighbourIdx = (1 * bloomW + 2) * 4;
	EXPECT_GT(actual[neighbourIdx + 2], 0u);

	device->Release_Texture(scene);
}

TEST(RenderPostChain, AllEightFlagCombinationsMatchCpuReference)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost probe(*device);
	std::string error;
	if (!Backend_Has_Shaders(probe, error))
		GTEST_SKIP() << error;

	constexpr std::uint32_t width = 16;
	constexpr std::uint32_t height = 16;
	const auto scenePixels = High_Contrast_Scene(width, height);
	const TextureId scene = Upload_BGRA(*device, width, height, scenePixels, "post 8 combos scene");

	std::array<std::vector<std::uint8_t>, 8> outputs;
	for (int mask = 0; mask < 8; ++mask)
	{
		const bool doBloom = (mask & 1) != 0;
		const bool doHdr = (mask & 2) != 0;
		const bool doFxaa = (mask & 4) != 0;

		W3DLayerPost post(*device);
		post.Resize(static_cast<int>(width), static_cast<int>(height), 0);
		W3DLayerPostSettings settings;
		settings.enabled = true;
		settings.bloom = doBloom;
		settings.hdr = doHdr;
		settings.fxaa = doFxaa;

		device->Begin_Frame();
		const TextureId output = post.Apply(scene, settings);
		ASSERT_TRUE(output) << "mask " << mask;
		if (mask == 0)
		{
			EXPECT_EQ(output.value, scene.value);
			EXPECT_EQ(post.Counts().targets, 0u);
		}
		else
		{
			EXPECT_NE(output.value, scene.value);
			const std::uint32_t fullTargets = ((doBloom || doHdr) && doFxaa) ? 2u : 1u;
			const std::uint32_t bloomTargets = doBloom ? 2u : 0u;
			EXPECT_EQ(post.Counts().targets, fullTargets + bloomTargets) << "mask " << mask;
		}
		TextureRegion region;
		region.width = width;
		region.height = height;
		const ReadbackId readback = device->Read_Texture(output, region);
		ASSERT_TRUE(readback);
		device->End_Frame();

		ASSERT_TRUE(Wait_Readback(*device, readback));
		outputs[static_cast<std::size_t>(mask)].resize(width * height * 4);
		ASSERT_TRUE(device->Take_Readback(readback, outputs[static_cast<std::size_t>(mask)].data(), width * 4));

		const auto expected = Cpu_Post_Chain(scenePixels, width, height, doBloom, doHdr, doFxaa);
		const std::string tag = "mask=" + std::to_string(mask);
		Expect_Images_Near(outputs[static_cast<std::size_t>(mask)], expected, 2, tag.c_str());
	}

	EXPECT_NE(outputs[1], outputs[3]);
	EXPECT_NE(outputs[2], outputs[3]);
	EXPECT_NE(outputs[0], outputs[2]);
	EXPECT_NE(outputs[3], outputs[7]);
	EXPECT_NE(outputs[0], outputs[4]);

	device->Release_Texture(scene);
}

TEST(RenderPostChain, ResizeRecreatesPostTargetsAtNewResolution)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	const auto smallScenePixels = High_Contrast_Scene(16, 16);
	const TextureId smallScene = Upload_BGRA(*device, 16, 16, smallScenePixels, "resize small");
	post.Resize(16, 16, 0);

	W3DLayerPostSettings settings;
	settings.enabled = true;
	settings.bloom = true;
	settings.hdr = true;

	device->Begin_Frame();
	const TextureId smallOut = post.Apply(smallScene, settings);
	device->End_Frame();
	ASSERT_TRUE(smallOut);
	EXPECT_EQ(post.Counts().targets, 3u);
	EXPECT_EQ(post.Counts().width, 16);
	EXPECT_EQ(post.Counts().height, 16);

	post.Resize(32, 24, 0);
	EXPECT_EQ(post.Counts().targets, 0u);
	EXPECT_EQ(post.Counts().bytes, 0u);
	EXPECT_EQ(post.Counts().width, 32);
	EXPECT_EQ(post.Counts().height, 24);

	const auto bigScenePixels = High_Contrast_Scene(32, 24);
	const TextureId bigScene = Upload_BGRA(*device, 32, 24, bigScenePixels, "resize big");

	device->Begin_Frame();
	const TextureId bigOut = post.Apply(bigScene, settings);
	ASSERT_TRUE(bigOut);
	TextureRegion region;
	region.width = 32;
	region.height = 24;
	const ReadbackId readback = device->Read_Texture(bigOut, region);
	ASSERT_TRUE(readback);
	device->End_Frame();

	ASSERT_TRUE(Wait_Readback(*device, readback));
	std::vector<std::uint8_t> actual(32 * 24 * 4);
	ASSERT_TRUE(device->Take_Readback(readback, actual.data(), 32 * 4));

	EXPECT_EQ(post.Counts().targets, 3u);
	EXPECT_EQ(post.Counts().bytes, std::uint64_t(32 * 24 * 4) + std::uint64_t(8 * 6 * 4) * 2u);
	const auto expected = Cpu_Post_Chain(bigScenePixels, 32, 24, true, true, false);
	Expect_Images_Near(actual, expected, 2, "resized 32x24");

	device->Release_Texture(bigScene);
	device->Release_Texture(smallScene);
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

RetailFX::Parameter Make_Sampler_Param(const char *name, RetailFX::ValueType type, const char *textureName, bool volume)
{
	RetailFX::Parameter param{};
	param.value.name = name;
	param.value.type = type;
	RetailFX::State texRef{};
	texRef.operation = 164;
	texRef.value.type = RetailFX::ValueType::Texture;
	texRef.resourceUsage = RetailFX::ResourceUsage::Parameter;
	texRef.parameterReference = textureName;
	param.value.samplerStates.push_back(std::move(texRef));
	param.value.samplerStates.push_back(Make_Const_State(165, 3));
	param.value.samplerStates.push_back(Make_Const_State(166, 3));
	if (volume)
		param.value.samplerStates.push_back(Make_Const_State(167, 3));
	param.value.samplerStates.push_back(Make_Const_State(169, 2));
	param.value.samplerStates.push_back(Make_Const_State(170, 2));
	param.value.samplerStates.push_back(Make_Const_State(171, 0));
	return param;
}

RetailFX::Effect Make_Lookup_Effect()
{
	std::vector<std::uint32_t> vsWords;
	vsWords.push_back(0xfffe0101u);
	Append_Ctab(vsWords, 0xfffe0101u, {});
	vsWords.insert(vsWords.end(), {
		0x0000001fu, 0x80000000u, 0x900f0000u,
		0x0000001fu, 0x80000005u, 0x900f0001u,
		0x00000001u, 0xc00f0000u, 0x90e40000u,
		0x00000001u, 0xe00f0000u, 0x90e40001u,
		0x0000ffffu
	});

	std::vector<std::uint32_t> psWords;
	psWords.push_back(0xffff0200u);
	Append_Ctab(psWords, 0xffff0200u, {
		{"BlendFactor", 2, 0, 1},
		{"FrameBufferSampler", 3, 0, 1},
		{"LookupTableSampler", 3, 1, 1}
	});
	psWords.insert(psWords.end(), {
		0x0200001fu, 0x80000000u, 0xb0030000u,
		0x0200001fu, 0x90000000u, 0xa00f0800u,
		0x0200001fu, 0xa0000000u, 0xa00f0801u,
		0x03000042u, 0x800f0000u, 0xb0e40000u, 0xa0e40800u,
		0x03000042u, 0x800f0001u, 0x80e40000u, 0xa0e40801u,
		0x04000012u, 0x80070000u, 0xa0000000u, 0x80e40001u, 0x80e40000u,
		0x02000001u, 0x800f0800u, 0x80e40000u,
		0x0000ffffu
	});

	RetailFX::Effect effect;
	effect.parameters.push_back(Make_Sampler_Param("FrameBufferSampler", RetailFX::ValueType::Sampler2D, "FrameBufferTexture", false));
	effect.parameters.push_back(Make_Sampler_Param("LookupTableSampler", RetailFX::ValueType::Sampler3D, "LookupTexture", true));

	RetailFX::Pass pass;
	pass.name = "P0";
	for (const auto &[op, value] : std::array<std::pair<std::uint32_t, std::uint32_t>, 7>{{
		{59, 0}, {0, 0}, {3, 0}, {8, 1}, {13, 0}, {4, 0}, {14, 0}}})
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
	psState.resourceUsage = RetailFX::ResourceUsage::Program;
	psState.resource = Encode_Words(psWords);
	pass.states.push_back(std::move(psState));

	RetailFX::Technique technique;
	technique.name = "Default";
	technique.passes.push_back(std::move(pass));
	effect.techniques.push_back(std::move(technique));
	return effect;
}

constexpr std::uint32_t LookupVolumeSize = 32;

std::vector<std::uint8_t> Build_Lookup_Volume_BGRX()
{
	std::vector<std::uint8_t> voxels(std::size_t(LookupVolumeSize) * LookupVolumeSize * LookupVolumeSize * 4);
	for (std::uint32_t b = 0; b < LookupVolumeSize; ++b)
		for (std::uint32_t g = 0; g < LookupVolumeSize; ++g)
			for (std::uint32_t r = 0; r < LookupVolumeSize; ++r)
			{
				const float fr = static_cast<float>(r) / static_cast<float>(LookupVolumeSize - 1);
				const float fg = static_cast<float>(g) / static_cast<float>(LookupVolumeSize - 1);
				const float fb = static_cast<float>(b) / static_cast<float>(LookupVolumeSize - 1);
				const float outR = Clamp01(0.10f + 0.35f * fr + 0.50f * fb);
				const float outG = Clamp01(0.05f + 0.65f * fg + 0.25f * fr);
				const float outB = Clamp01(0.90f - 0.55f * fb - 0.25f * fg);
				const std::size_t idx = ((std::size_t(b) * LookupVolumeSize + g) * LookupVolumeSize + r) * 4;
				voxels[idx + 0] = To_Byte(outB);
				voxels[idx + 1] = To_Byte(outG);
				voxels[idx + 2] = To_Byte(outR);
				voxels[idx + 3] = 255;
			}
	return voxels;
}

TextureId Upload_Lookup_Volume(Device &device, const std::vector<std::uint8_t> &voxels, const char *label)
{
	TextureDesc desc;
	desc.kind = TextureKind::Volume;
	desc.format = PixelFormat::BGRX8;
	desc.width = LookupVolumeSize;
	desc.height = LookupVolumeSize;
	desc.depth = LookupVolumeSize;
	desc.usage = TextureUsage::Sampled | TextureUsage::CopyDestination;
	desc.label = label;
	const TextureId volume = device.Create_Texture(desc);
	EXPECT_TRUE(volume);
	TextureRegion region;
	region.width = LookupVolumeSize;
	region.height = LookupVolumeSize;
	region.depth = LookupVolumeSize;
	device.Upload_Texture(volume, region, voxels.data(), LookupVolumeSize * 4, LookupVolumeSize * LookupVolumeSize * 4);
	return volume;
}

Float4 Read_Voxel_RGBA(const std::vector<std::uint8_t> &voxels, int r, int g, int b)
{
	const std::size_t idx = ((static_cast<std::size_t>(b) * LookupVolumeSize + static_cast<std::size_t>(g)) *
		LookupVolumeSize + static_cast<std::size_t>(r)) * 4;
	return {voxels[idx + 2] / 255.0f, voxels[idx + 1] / 255.0f, voxels[idx + 0] / 255.0f, 1.0f};
}

Float4 Sample_Linear_Clamp_3D(const std::vector<std::uint8_t> &voxels, float u, float v, float w)
{
	const float maxIdx = static_cast<float>(LookupVolumeSize - 1);
	const float fx = std::clamp(u * static_cast<float>(LookupVolumeSize) - 0.5f, 0.0f, maxIdx);
	const float fy = std::clamp(v * static_cast<float>(LookupVolumeSize) - 0.5f, 0.0f, maxIdx);
	const float fz = std::clamp(w * static_cast<float>(LookupVolumeSize) - 0.5f, 0.0f, maxIdx);
	const int x0 = static_cast<int>(std::floor(fx));
	const int y0 = static_cast<int>(std::floor(fy));
	const int z0 = static_cast<int>(std::floor(fz));
	const int x1 = std::min(x0 + 1, static_cast<int>(LookupVolumeSize - 1));
	const int y1 = std::min(y0 + 1, static_cast<int>(LookupVolumeSize - 1));
	const int z1 = std::min(z0 + 1, static_cast<int>(LookupVolumeSize - 1));
	const float tx = fx - static_cast<float>(x0);
	const float ty = fy - static_cast<float>(y0);
	const float tz = fz - static_cast<float>(z0);

	Float4 out{};
	for (int ch = 0; ch < 4; ++ch)
	{
		const float c000 = Read_Voxel_RGBA(voxels, x0, y0, z0)[ch];
		const float c100 = Read_Voxel_RGBA(voxels, x1, y0, z0)[ch];
		const float c010 = Read_Voxel_RGBA(voxels, x0, y1, z0)[ch];
		const float c110 = Read_Voxel_RGBA(voxels, x1, y1, z0)[ch];
		const float c001 = Read_Voxel_RGBA(voxels, x0, y0, z1)[ch];
		const float c101 = Read_Voxel_RGBA(voxels, x1, y0, z1)[ch];
		const float c011 = Read_Voxel_RGBA(voxels, x0, y1, z1)[ch];
		const float c111 = Read_Voxel_RGBA(voxels, x1, y1, z1)[ch];
		const float c00 = c000 + (c100 - c000) * tx;
		const float c10 = c010 + (c110 - c010) * tx;
		const float c01 = c001 + (c101 - c001) * tx;
		const float c11 = c011 + (c111 - c011) * tx;
		const float c0 = c00 + (c10 - c00) * ty;
		const float c1 = c01 + (c11 - c01) * ty;
		out[ch] = c0 + (c1 - c0) * tz;
	}
	return out;
}

std::vector<std::uint8_t> Cpu_Color_Lookup(const std::vector<std::uint8_t> &scene, const std::vector<std::uint8_t> &voxels,
	std::uint32_t width, std::uint32_t height, float blend)
{
	std::vector<std::uint8_t> out(std::size_t(width) * height * 4, 0);
	for (std::uint32_t y = 0; y < height; ++y)
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const Float4 src = Read_Texel_RGBA(scene, width, static_cast<int>(x), static_cast<int>(y));
			const Float4 graded = Sample_Linear_Clamp_3D(voxels, src[0], src[1], src[2]);
			Float4 rgba = src;
			for (int ch = 0; ch < 3; ++ch)
				rgba[ch] = src[ch] + blend * (graded[ch] - src[ch]);
			Store_BGRA(out, width, x, y, rgba);
		}
	return out;
}

TEST(RenderPostChain, ColorLookup3DVolumeMatchesCpuReference)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	const RetailFX::Effect effect = Make_Lookup_Effect();
	ASSERT_TRUE(post.Configure_Lookup_Effect(effect, &error)) << error;
	EXPECT_TRUE(post.Has_Lookup_Effect());

	constexpr std::uint32_t width = 16;
	constexpr std::uint32_t height = 16;
	const auto scenePixels = Pattern_BGRA(width, height);
	const TextureId scene = Upload_BGRA(*device, width, height, scenePixels, "lookup scene");
	const auto voxels = Build_Lookup_Volume_BGRX();
	const TextureId volume = Upload_Lookup_Volume(*device, voxels, "lookup volume");
	post.Resize(static_cast<int>(width), static_cast<int>(height), 0);

	for (const float blend : {0.5f, 1.0f})
	{
		W3DLayerPostSettings settings;
		settings.enabled = true;
		settings.lookupBlend = blend;
		settings.lookupVolume = volume;

		device->Begin_Frame();
		const TextureId output = post.Apply(scene, settings);
		ASSERT_TRUE(output);
		EXPECT_NE(output.value, scene.value);
		EXPECT_EQ(post.Counts().targets, 1u);
		TextureRegion region;
		region.width = width;
		region.height = height;
		const ReadbackId readback = device->Read_Texture(output, region);
		ASSERT_TRUE(readback);
		device->End_Frame();

		ASSERT_TRUE(Wait_Readback(*device, readback));
		std::vector<std::uint8_t> actual(width * height * 4);
		ASSERT_TRUE(device->Take_Readback(readback, actual.data(), width * 4));
		const auto expected = Cpu_Color_Lookup(scenePixels, voxels, width, height, blend);
		const std::string tag = "lookup blend=" + std::to_string(blend);
		Expect_Images_Near(actual, expected, 2, tag.c_str());
		EXPECT_NE(actual, scenePixels);
	}

	W3DLayerPostSettings off;
	off.enabled = true;
	off.lookupBlend = 0.0f;
	off.lookupVolume = volume;
	device->Begin_Frame();
	const TextureId untouched = post.Apply(scene, off);
	device->End_Frame();
	EXPECT_EQ(untouched.value, scene.value);

	device->Release_Texture(volume);
	device->Release_Texture(scene);
}

TEST(RenderPostChain, LazyLookupLoaderConfiguresAndDrawsOnFirstLookupFrame)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	int loads = 0;
	post.Set_Lookup_Effect_Loader([&]() -> std::optional<RetailFX::Effect> {
		++loads;
		return Make_Lookup_Effect();
	});

	constexpr std::uint32_t width = 16;
	constexpr std::uint32_t height = 16;
	const auto scenePixels = Pattern_BGRA(width, height);
	const TextureId scene = Upload_BGRA(*device, width, height, scenePixels, "lazy lookup scene");
	const auto voxels = Build_Lookup_Volume_BGRX();
	const TextureId volume = Upload_Lookup_Volume(*device, voxels, "lazy lookup volume");
	post.Resize(static_cast<int>(width), static_cast<int>(height), 0);

	W3DLayerPostSettings off;
	off.enabled = true;
	off.lookupBlend = 0.0f;
	off.lookupVolume = volume;
	device->Begin_Frame();
	const TextureId untouched = post.Apply(scene, off);
	device->End_Frame();
	EXPECT_EQ(untouched.value, scene.value);
	EXPECT_EQ(loads, 0);
	EXPECT_FALSE(post.Has_Lookup_Effect());

	for (const float blend : {1.0f, 0.5f})
	{
		W3DLayerPostSettings settings;
		settings.enabled = true;
		settings.lookupBlend = blend;
		settings.lookupVolume = volume;

		device->Begin_Frame();
		const TextureId output = post.Apply(scene, settings);
		ASSERT_TRUE(output);
		EXPECT_NE(output.value, scene.value);
		EXPECT_EQ(loads, 1);
		EXPECT_TRUE(post.Has_Lookup_Effect());
		TextureRegion region;
		region.width = width;
		region.height = height;
		const ReadbackId readback = device->Read_Texture(output, region);
		ASSERT_TRUE(readback);
		device->End_Frame();

		ASSERT_TRUE(Wait_Readback(*device, readback));
		std::vector<std::uint8_t> actual(width * height * 4);
		ASSERT_TRUE(device->Take_Readback(readback, actual.data(), width * 4));
		const auto expected = Cpu_Color_Lookup(scenePixels, voxels, width, height, blend);
		Expect_Images_Near(actual, expected, 2, "lazy lookup");
	}

	device->Release_Texture(volume);
	device->Release_Texture(scene);
}

TEST(RenderPostChain, ColorLookupChainsWithBloomHdrAndFxaa)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	const RetailFX::Effect effect = Make_Lookup_Effect();
	ASSERT_TRUE(post.Configure_Lookup_Effect(effect, &error)) << error;

	constexpr std::uint32_t width = 16;
	constexpr std::uint32_t height = 16;
	const auto scenePixels = High_Contrast_Scene(width, height);
	const TextureId scene = Upload_BGRA(*device, width, height, scenePixels, "lookup chain scene");
	const auto voxels = Build_Lookup_Volume_BGRX();
	const TextureId volume = Upload_Lookup_Volume(*device, voxels, "lookup chain volume");
	post.Resize(static_cast<int>(width), static_cast<int>(height), 0);

	W3DLayerPostSettings settings;
	settings.enabled = true;
	settings.lookupBlend = 0.75f;
	settings.lookupVolume = volume;
	settings.bloom = true;
	settings.hdr = true;
	settings.fxaa = true;

	device->Begin_Frame();
	const TextureId output = post.Apply(scene, settings);
	ASSERT_TRUE(output);
	EXPECT_NE(output.value, scene.value);
	EXPECT_EQ(post.Counts().targets, 4u);
	TextureRegion region;
	region.width = width;
	region.height = height;
	const ReadbackId readback = device->Read_Texture(output, region);
	ASSERT_TRUE(readback);
	device->End_Frame();

	ASSERT_TRUE(Wait_Readback(*device, readback));
	std::vector<std::uint8_t> actual(width * height * 4);
	ASSERT_TRUE(device->Take_Readback(readback, actual.data(), width * 4));

	const auto graded = Cpu_Color_Lookup(scenePixels, voxels, width, height, 0.75f);
	const auto expected = Cpu_Post_Chain(graded, width, height, true, true, true);
	Expect_Images_Near(actual, expected, 2, "lookup+bloom+hdr+fxaa");

	const auto withoutLookup = Cpu_Post_Chain(scenePixels, width, height, true, true, true);
	EXPECT_NE(actual, withoutLookup);

	device->Release_Texture(volume);
	device->Release_Texture(scene);
}

std::vector<std::uint8_t> Cpu_Glow_Blur(const std::vector<std::uint8_t> &src, std::uint32_t size, bool vertical,
	const std::vector<W3DLayerGlowTap> &taps)
{
	std::vector<std::uint8_t> out(std::size_t(size) * size * 4, 0);
	const float invSize = 1.0f / static_cast<float>(size);
	for (std::uint32_t y = 0; y < size; ++y)
		for (std::uint32_t x = 0; x < size; ++x)
		{
			const float u = (static_cast<float>(x) + 0.5f) * invSize;
			const float v = (static_cast<float>(y) + 0.5f) * invSize;
			Float4 acc = {0.0f, 0.0f, 0.0f, 0.0f};
			for (std::size_t batch = 0; batch < taps.size(); batch += 4)
			{
				Float4 sum = {0.0f, 0.0f, 0.0f, 0.0f};
				for (std::size_t k = 0; k < 4; ++k)
				{
					const W3DLayerGlowTap tap = (batch + k < taps.size()) ? taps[batch + k] : W3DLayerGlowTap{};
					const float offset = tap.offset * invSize;
					const float su = vertical ? u : u + offset;
					const float sv = vertical ? v + offset : v;
					const float w = std::clamp(tap.weight, -1.0f, 1.0f);
					const Float4 sample = Sample_Linear_Clamp(src, size, size, su, sv);
					for (int ch = 0; ch < 4; ++ch)
						sum[ch] += sample[ch] * w;
				}
				for (int ch = 0; ch < 4; ++ch)
					sum[ch] = Clamp01(sum[ch]);
				if (batch == 0)
					acc = sum;
				else
					for (int ch = 0; ch < 4; ++ch)
						acc[ch] = Clamp01(sum[ch] + acc[ch] * (1.0f - sum[ch]));
			}
			Store_BGRA(out, size, x, y, acc);
		}
	return out;
}

std::vector<std::uint8_t> Cpu_Glow_Composite(const std::vector<std::uint8_t> &background, std::uint32_t width,
	std::uint32_t height, const std::vector<std::uint8_t> &glow, std::uint32_t glowSize, const Viewport &viewport)
{
	std::vector<std::uint8_t> out = background;
	const std::uint32_t vx = static_cast<std::uint32_t>(viewport.x);
	const std::uint32_t vy = static_cast<std::uint32_t>(viewport.y);
	const std::uint32_t vw = static_cast<std::uint32_t>(viewport.width);
	const std::uint32_t vh = static_cast<std::uint32_t>(viewport.height);
	for (std::uint32_t y = vy; y < vy + vh && y < height; ++y)
		for (std::uint32_t x = vx; x < vx + vw && x < width; ++x)
		{
			const float u = (static_cast<float>(x - vx) + 0.5f) / static_cast<float>(vw);
			const float v = (static_cast<float>(y - vy) + 0.5f) / static_cast<float>(vh);
			const Float4 src = Sample_Linear_Clamp(glow, glowSize, glowSize, u, v);
			const Float4 dst = Read_Texel_RGBA(background, width, static_cast<int>(x), static_cast<int>(y));
			Float4 blended{};
			for (int ch = 0; ch < 4; ++ch)
				blended[ch] = Clamp01(src[ch] + dst[ch] * (1.0f - src[ch]));
			Store_BGRA(out, width, x, y, blended);
		}
	return out;
}

TEST(RenderPostChain, GlowKernelMatchesRetailFormula)
{
	W3DLayerGlowConfig invalid;
	invalid.diameter = 0;
	invalid.textureWidth = 16;
	EXPECT_TRUE(Build_Retail_Glow_Kernel(invalid).empty());
	invalid.diameter = 17;
	EXPECT_TRUE(Build_Retail_Glow_Kernel(invalid).empty());

	W3DLayerGlowConfig config;
	config.diameter = 7;
	config.intensity = 0.8f;
	config.textureWidth = 16;
	config.radiusScale1 = 1.5f;
	config.amplitude1 = 0.25f;
	config.radiusScale2 = 0.5f;
	config.amplitude2 = 0.15f;
	const auto taps = Build_Retail_Glow_Kernel(config);
	ASSERT_EQ(taps.size(), 8u);
	EXPECT_EQ(taps.back().offset, 0.0f);
	EXPECT_EQ(taps.back().weight, 0.0f);

	const float scale = 15.0f / 7.0f;
	const float ampScale = (1.0f + scale) * 0.5f;
	for (int i = 0; i < 7; ++i)
	{
		const float offset = static_cast<float>(i) - 3.0f - 0.1f;
		const float dist = offset / 3.0f;
		const float sq = dist * dist;
		const float expectedWeight = ampScale *
			(config.amplitude1 / std::exp(sq * config.radiusScale1) +
			 config.amplitude2 / std::exp(sq * config.radiusScale2)) * config.intensity;
		EXPECT_NEAR(taps[static_cast<std::size_t>(i)].offset, offset, 1e-6f);
		EXPECT_NEAR(taps[static_cast<std::size_t>(i)].weight, expectedWeight, 1e-6f);
	}
}

TEST(RenderPostChain, GlowBlurAndCompositeMatchesCpuReference)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	W3DLayerPost post(*device);
	std::string error;
	if (!Backend_Has_Shaders(post, error))
		GTEST_SKIP() << error;

	constexpr std::uint32_t targetW = 16;
	constexpr std::uint32_t targetH = 16;
	constexpr std::uint32_t glowSize = 16;

	W3DLayerGlowConfig config;
	config.diameter = 7;
	config.intensity = 1.0f;
	config.textureWidth = static_cast<int>(glowSize);
	config.radiusScale1 = 1.5f;
	config.amplitude1 = 0.25f;
	config.radiusScale2 = 0.5f;
	config.amplitude2 = 0.15f;
	const auto taps = Build_Retail_Glow_Kernel(config);
	ASSERT_EQ(taps.size(), 8u);

	std::vector<std::uint8_t> glowPixels(std::size_t(glowSize) * glowSize * 4, 0);
	for (std::uint32_t y = 6; y < 10; ++y)
		for (std::uint32_t x = 6; x < 10; ++x)
			Store_BGRA(glowPixels, glowSize, x, y, {0.95f, 0.45f, 0.10f, 1.0f});
	const TextureId glowSource = Upload_BGRA(*device, glowSize, glowSize, glowPixels, "glow test source");

	std::vector<std::uint8_t> background(std::size_t(targetW) * targetH * 4, 0);
	for (std::uint32_t y = 0; y < targetH; ++y)
		for (std::uint32_t x = 0; x < targetW; ++x)
			Store_BGRA(background, targetW, x, y, {
				0.10f + 0.02f * static_cast<float>(x),
				0.20f + 0.02f * static_cast<float>(y),
				0.40f,
				0.85f
			});

	TextureDesc targetDesc;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.width = targetW;
	targetDesc.height = targetH;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::Sampled | TextureUsage::CopySource | TextureUsage::CopyDestination;
	targetDesc.label = "glow composite target";
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);
	TextureRegion fullRegion;
	fullRegion.width = targetW;
	fullRegion.height = targetH;
	device->Upload_Texture(target, fullRegion, background.data(), targetW * 4, targetW * targetH * 4);

	post.Resize(static_cast<int>(targetW), static_cast<int>(targetH), static_cast<int>(glowSize));
	const Viewport viewport{2.0f, 2.0f, 12.0f, 12.0f, 0.0f, 1.0f};

	device->Begin_Frame();
	ASSERT_TRUE(post.Apply_Glow(glowSource, target, viewport, taps));
	const TextureId blurred = post.Glow_Target();
	ASSERT_TRUE(blurred);
	EXPECT_TRUE(post.Glow_Depth_Target());
	EXPECT_EQ(post.Counts().targets, 3u);
	TextureRegion glowRegion;
	glowRegion.width = glowSize;
	glowRegion.height = glowSize;
	const ReadbackId blurReadback = device->Read_Texture(blurred, glowRegion);
	const ReadbackId compReadback = device->Read_Texture(target, fullRegion);
	ASSERT_TRUE(blurReadback);
	ASSERT_TRUE(compReadback);
	device->End_Frame();

	ASSERT_TRUE(Wait_Readback(*device, blurReadback));
	ASSERT_TRUE(Wait_Readback(*device, compReadback));
	std::vector<std::uint8_t> actualBlur(glowSize * glowSize * 4);
	std::vector<std::uint8_t> actualComp(targetW * targetH * 4);
	ASSERT_TRUE(device->Take_Readback(blurReadback, actualBlur.data(), glowSize * 4));
	ASSERT_TRUE(device->Take_Readback(compReadback, actualComp.data(), targetW * 4));

	const auto expectedBlurH = Cpu_Glow_Blur(glowPixels, glowSize, false, taps);
	const auto expectedBlur = Cpu_Glow_Blur(expectedBlurH, glowSize, true, taps);
	Expect_Images_Near(actualBlur, expectedBlur, 3, "glow blur target");

	const auto expectedComp = Cpu_Glow_Composite(background, targetW, targetH, expectedBlur, glowSize, viewport);
	Expect_Images_Near(actualComp, expectedComp, 3, "glow composite target");

	for (std::uint32_t y = 0; y < targetH; ++y)
		for (std::uint32_t x = 0; x < targetW; ++x)
			if (x < 2 || x >= 14 || y < 2 || y >= 14)
				for (std::uint32_t ch = 0; ch < 4; ++ch)
				{
					const std::size_t idx = (std::size_t(y) * targetW + x) * 4 + ch;
					EXPECT_EQ(actualComp[idx], background[idx]) << "outside (" << x << "," << y << ") ch " << ch;
				}

	const std::size_t cornerInside = (2 * targetW + 2) * 4;
	EXPECT_GE(actualComp[cornerInside + 0], background[cornerInside + 0]);
	const std::size_t centerInside = (8 * targetW + 8) * 4;
	EXPECT_GT(actualComp[centerInside + 2], background[centerInside + 2] + 40);

	device->Release_Texture(target);
	device->Release_Texture(glowSource);
}

}
