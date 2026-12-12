#pragma once

#include "RenderDevice.h"
#include "RenderInstanceBatches.h"
#include "RetailShader/Spirv.h"
#include "RetailShader/Translator.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace instance_scene
{
using namespace Render;

constexpr std::uint32_t Width = 24;
constexpr std::uint32_t Height = 8;
constexpr unsigned DrawCount = 3;

const std::vector<std::uint32_t> VertexTokens = {
	0xfffe0101,
	0x00000002, 0x800f0000, 0x90e40000, 0xa0e40000,
	0x00000002, 0xc00f0000, 0x80e40000, 0xa0e40004,
	0x00000002, 0xd00f0000, 0xa0e40005, 0xa0e40006,
	0x0000ffff,
};

const std::vector<std::uint32_t> PixelTokens = {
	0xffff0200,
	0x0200001f, 0x80000000, 0x900f0000,
	0x03000002, 0x800f0000, 0x90e40000, 0xa0e40001,
	0x03000002, 0x800f0000, 0x80e40000, 0xa0e40000,
	0x02000001, 0x800f0800, 0x80e40000,
	0x0000ffff,
};

const std::vector<std::uint32_t> RelativeVertexTokens = {
	0xfffe0101,
	0x00000001, 0xb0010000, 0xa0000000,
	0x00000001, 0xd00f0000, 0xa0e42004,
	0x00000001, 0xc00f0000, 0x90e40000,
	0x0000ffff,
};

enum class Route
{
	SpirvWriter,
	GlslText
};

struct Program
{
	ShaderId shader;
	RetailShader::Interface shaderInterface;
};

struct Position
{
	float x, y, z;
};

inline RetailShader::Constants Vertex_Constants(unsigned draw)
{
	RetailShader::Constants constants;
	const float offset = float(draw) * 2.0f / DrawCount;
	constants.c[0][2] = 0.25f;
	constants.c[4][0] = offset;
	constants.c[5][0] = 0.2f * float(draw + 1);
	constants.c[5][3] = 1.0f;
	constants.c[6][1] = 0.15f * float(draw + 1);
	return constants;
}

inline RetailShader::Constants Pixel_Constants(unsigned draw)
{
	RetailShader::Constants constants;
	constants.c[0][0] = 0.1f;
	constants.c[1][2] = 0.25f * float(draw + 1);
	return constants;
}

inline RetailShader::Constants Light_Constants(unsigned draw)
{
	RetailShader::Constants constants;
	constants.c[0][0] = 1.0f;
	constants.c[4][2] = 1.0f;
	constants.c[5][0] = 0.25f * float(draw + 1);
	constants.c[5][3] = 1.0f;
	constants.c[6][1] = 1.0f;
	return constants;
}

inline std::array<Position, 3> Triangle()
{
	return {{{-1.0f, -1.0f, 0.25f}, {-1.0f, 1.0f, 0.25f}, {-1.0f + 2.0f / DrawCount, -1.0f, 0.25f}}};
}

struct PipelineStates
{
	bool additive = false;
	std::optional<DepthStencilState> depth;
	bool alphaBlend = false;
};

class Scene
{
public:
	Scene()
	{
		std::string error;
		device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		EXPECT_TRUE(device) << error;
		TextureDesc desc;
		desc.format = PixelFormat::BGRA8;
		desc.width = Width;
		desc.height = Height;
		desc.usage = TextureUsage::Sampled | TextureUsage::ColorTarget | TextureUsage::CopySource;
		target = device->Create_Texture(desc);
		TextureDesc depthDesc;
		depthDesc.format = PixelFormat::Depth32Float;
		depthDesc.width = Width;
		depthDesc.height = Height;
		depthDesc.usage = TextureUsage::DepthTarget;
		depth = device->Create_Texture(depthDesc);
	}

	Program Create(const std::vector<std::uint32_t> &tokens, const RetailShader::Options &options, Route route)
	{
		std::string error;
		const bool pixel = (tokens.front() >> 16) == 0xffffu;
		const auto translation = RetailShader::translate(tokens, options, error);
		EXPECT_TRUE(translation) << error;
		if (!translation)
			return {};
		std::vector<std::uint32_t> words = translation->spirv;
		if (route == Route::GlslText)
		{
			const auto compiled = RetailShader::spirvFromGlsl(translation->text, pixel, error);
			EXPECT_TRUE(compiled) << error << translation->text;
			if (!compiled)
				return {};
			words = *compiled;
		}
		ShaderDesc desc;
		desc.stage = pixel ? ShaderStage::Pixel : ShaderStage::Vertex;
		desc.spirv = words.data();
		desc.spirvWords = words.size();
		desc.floatRegisters = translation->shaderInterface.floatConstantsUsed;
		const ShaderId shader = device->Create_Shader(desc, &error);
		EXPECT_TRUE(shader) << error;
		return {shader, translation->shaderInterface};
	}

	PipelineId Pipeline(const Program &vertex, const Program &pixel, const PipelineStates &states = {})
	{
		VertexLayoutDesc layout;
		layout.attributes[0] = {0, 0, 0, AttributeFormat::Float3};
		layout.attributeCount = 1;
		layout.streams[0].stride = sizeof(Position);
		layout.streamCount = 1;
		if (vertex.shaderInterface.skinned)
		{
			EXPECT_TRUE(Add_Skin_Stream(layout));
		}
		else if (vertex.shaderInterface.instanceIndex && !vertex.shaderInterface.instanceStorage)
		{
			layout.attributes[1] = {RetailShader::instanceIndexLocation, 1, 0, AttributeFormat::UByte4};
			layout.attributeCount = 2;
			layout.streams[1].stride = 4;
			layout.streamCount = 2;
		}
		PipelineDesc desc;
		desc.vertexShader = vertex.shader;
		desc.pixelShader = pixel.shader;
		desc.vertexLayout = device->Create_Vertex_Layout(layout);
		desc.targets.colorCount = 1;
		desc.targets.color[0] = PixelFormat::BGRA8;
		desc.raster.cull = CullMode::None;
		desc.depthStencil.depthTest = false;
		desc.depthStencil.depthWrite = false;
		if (states.depth)
		{
			desc.depthStencil = *states.depth;
			desc.targets.depth = PixelFormat::Depth32Float;
		}
		if (states.additive)
		{
			desc.blend[0].enabled = true;
			desc.blend[0].destinationColor = BlendFactor::One;
		}
		if (states.alphaBlend)
		{
			desc.blend[0].enabled = true;
			desc.blend[0].sourceColor = BlendFactor::SourceAlpha;
			desc.blend[0].destinationColor = BlendFactor::InverseSourceAlpha;
		}
		std::string error;
		const PipelineId pipeline = device->Create_Pipeline(desc, &error);
		EXPECT_TRUE(pipeline) << error;
		return pipeline;
	}

	TransientAllocation Copy(BufferUsage usage, const void *data, std::size_t bytes, std::size_t reserve = 0)
	{
		const auto allocation = device->Allocate_Transient(usage, std::uint32_t(std::max(bytes, reserve)));
		EXPECT_TRUE(allocation);
		if (allocation)
			std::memcpy(allocation.cpu, data, bytes);
		return allocation;
	}

	void Uniforms(ShaderStage stage, const Program &program, const RetailShader::Constants &constants)
	{
		const auto packed = constants.pack(RetailShader::uniformLayout(program.shaderInterface));
		const auto allocation = Copy(BufferUsage::Uniform, packed.data(), packed.size());
		device->Set_Uniforms(stage, {allocation.buffer, allocation.offset, std::uint32_t(packed.size())});
	}

	void Instance_Uniforms(ShaderStage stage, const Program &program, bool pixel)
	{
		std::vector<float> block;
		for (unsigned draw = 0; draw < DrawCount; ++draw)
		{
			const auto constants = pixel ? Pixel_Constants(draw) : Vertex_Constants(draw);
			for (unsigned index = 0; index < RetailShader::floatConstantCount; ++index)
				if (program.shaderInterface.instanceRegisters.test(index))
					block.insert(block.end(), constants.c[index], constants.c[index] + 4);
		}
		constexpr std::uint32_t bound = 1024 * 16;
		const auto allocation = Copy(BufferUsage::Uniform, block.data(), block.size() * sizeof(float), bound);
		device->Set_Instance_Uniforms(stage, {allocation.buffer, allocation.offset, bound});
	}

	void Begin(bool useDepth = false)
	{
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::Clear;
		if (useDepth)
		{
			pass.depth.texture = depth;
			pass.depth.depthLoad = LoadAction::Clear;
			pass.depth.depthStore = StoreAction::DontCare;
		}
		device->Begin_Pass(pass);
		device->Set_Viewport({0, 0, float(Width), float(Height)});
		device->Set_Scissor({0, 0, Width, Height});
	}

	std::vector<std::uint8_t> End()
	{
		device->End_Pass();
		TextureRegion region;
		region.width = Width;
		region.height = Height;
		device->End_Frame();
		const ReadbackId after = device->Read_Texture(target, region);
		EXPECT_TRUE(after);
		const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!device->Readback_Ready(after) && std::chrono::steady_clock::now() < end)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		std::vector<std::uint8_t> pixels(Width * Height * 4);
		EXPECT_TRUE(device->Take_Readback(after, pixels.data(), Width * 4));
		return pixels;
	}

	std::unique_ptr<Device> device;
	TextureId target;
	TextureId depth;
};

inline bool Anything_Drawn(const std::vector<std::uint8_t> &pixels, std::uint32_t column)
{
	for (std::uint32_t y = 0; y < Height; ++y)
		if (pixels[(y * Width + column) * 4 + 2] != 0)
			return true;
	return false;
}

}
