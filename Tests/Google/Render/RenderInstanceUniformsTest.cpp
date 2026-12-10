#include "RenderDevice.h"
#include "RetailShader/Spirv.h"
#include "RetailShader/Translator.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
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

RetailShader::Constants Vertex_Constants(unsigned draw)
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

RetailShader::Constants Pixel_Constants(unsigned draw)
{
	RetailShader::Constants constants;
	constants.c[0][0] = 0.1f;
	constants.c[1][2] = 0.25f * float(draw + 1);
	return constants;
}

RetailShader::Constants Light_Constants(unsigned draw)
{
	RetailShader::Constants constants;
	constants.c[0][0] = 1.0f;
	constants.c[4][2] = 1.0f;
	constants.c[5][0] = 0.25f * float(draw + 1);
	constants.c[5][3] = 1.0f;
	constants.c[6][1] = 1.0f;
	return constants;
}

std::array<Position, 3> Triangle()
{
	return {{{-1.0f, -1.0f, 0.25f}, {-1.0f, 1.0f, 0.25f}, {-1.0f + 2.0f / DrawCount, -1.0f, 0.25f}}};
}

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

	PipelineId Pipeline(const Program &vertex, const Program &pixel)
	{
		VertexLayoutDesc layout;
		layout.attributes[0] = {0, 0, 0, AttributeFormat::Float3};
		layout.attributeCount = 1;
		layout.streams[0].stride = sizeof(Position);
		layout.streamCount = 1;
		if (vertex.shaderInterface.instanceIndex)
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

	void Begin()
	{
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::Clear;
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

	std::vector<std::uint8_t> Separate(Route route)
	{
		const Program vertex = Create(VertexTokens, {}, route);
		const Program pixel = Create(PixelTokens, {}, route);
		const PipelineId pipeline = Pipeline(vertex, pixel);
		Begin();
		device->Set_Pipeline(pipeline);
		const auto triangle = Triangle();
		const auto vertices = Copy(BufferUsage::Vertex, triangle.data(), sizeof(triangle));
		const VertexBufferBinding binding{vertices.buffer, vertices.offset};
		device->Set_Vertex_Buffers(0, &binding, 1);
		for (unsigned draw = 0; draw < DrawCount; ++draw)
		{
			Uniforms(ShaderStage::Vertex, vertex, Vertex_Constants(draw));
			Uniforms(ShaderStage::Pixel, pixel, Pixel_Constants(draw));
			device->Draw({3});
		}
		return End();
	}

	std::vector<std::uint8_t> Merged(Route route)
	{
		RetailShader::Options vertexOptions;
		vertexOptions.instance.floats.set(4).set(5).set(6);
		vertexOptions.instance.forwardIndex = true;
		RetailShader::Options pixelOptions;
		pixelOptions.instance.floats.set(1);
		const Program vertex = Create(VertexTokens, vertexOptions, route);
		const Program pixel = Create(PixelTokens, pixelOptions, route);
		EXPECT_EQ(vertex.shaderInterface.instanceSlots, 3u);
		EXPECT_EQ(pixel.shaderInterface.instanceSlots, 1u);
		const PipelineId pipeline = Pipeline(vertex, pixel);
		Begin();
		device->Set_Pipeline(pipeline);
		std::vector<Position> positions;
		std::vector<std::array<std::uint8_t, 4>> indices;
		for (unsigned draw = 0; draw < DrawCount; ++draw)
			for (const Position &position : Triangle())
			{
				positions.push_back(position);
				indices.push_back({std::uint8_t(draw), 0, 0, 0});
			}
		const auto vertices = Copy(BufferUsage::Vertex, positions.data(), positions.size() * sizeof(Position));
		const auto instances = Copy(BufferUsage::Vertex, indices.data(), indices.size() * 4);
		const std::array<VertexBufferBinding, 2> bindings{{{vertices.buffer, vertices.offset},
			{instances.buffer, instances.offset}}};
		device->Set_Vertex_Buffers(0, bindings.data(), 2);
		Uniforms(ShaderStage::Vertex, vertex, Vertex_Constants(0));
		Uniforms(ShaderStage::Pixel, pixel, Pixel_Constants(0));
		Instance_Uniforms(ShaderStage::Vertex, vertex, false);
		Instance_Uniforms(ShaderStage::Pixel, pixel, true);
		device->Draw({std::uint32_t(positions.size())});
		return End();
	}

	std::vector<std::uint8_t> Lights(Route route, bool merged)
	{
		RetailShader::Options options;
		if (merged)
			options.instance.floats.set(4).set(5).set(6);
		const Program vertex = Create(RelativeVertexTokens, options, route);
		const Program pixel = Create(PixelTokens, {}, route);
		EXPECT_EQ(vertex.shaderInterface.instanceSlots, merged ? 3u : 0u);
		const PipelineId pipeline = Pipeline(vertex, pixel);
		Begin();
		device->Set_Pipeline(pipeline);
		std::vector<Position> positions;
		std::vector<std::array<std::uint8_t, 4>> indices;
		for (unsigned draw = 0; draw < DrawCount; ++draw)
			for (Position position : Triangle())
			{
				position.x += float(draw) * 2.0f / DrawCount;
				positions.push_back(position);
				indices.push_back({std::uint8_t(draw), 0, 0, 0});
			}
		const auto vertices = Copy(BufferUsage::Vertex, positions.data(), positions.size() * sizeof(Position));
		const auto instances = Copy(BufferUsage::Vertex, indices.data(), indices.size() * 4);
		const std::array<VertexBufferBinding, 2> bindings{{{vertices.buffer, vertices.offset},
			{instances.buffer, instances.offset}}};
		device->Set_Vertex_Buffers(0, bindings.data(), merged ? 2 : 1);
		Uniforms(ShaderStage::Pixel, pixel, Pixel_Constants(0));
		if (merged)
		{
			Uniforms(ShaderStage::Vertex, vertex, Light_Constants(0));
			std::vector<float> block;
			for (unsigned draw = 0; draw < DrawCount; ++draw)
			{
				const auto constants = Light_Constants(draw);
				block.insert(block.end(), &constants.c[4][0], &constants.c[7][0]);
			}
			constexpr std::uint32_t bound = 1024 * 16;
			const auto allocation = Copy(BufferUsage::Uniform, block.data(), block.size() * sizeof(float), bound);
			device->Set_Instance_Uniforms(ShaderStage::Vertex, {allocation.buffer, allocation.offset, bound});
			device->Draw({std::uint32_t(positions.size())});
		}
		else
			for (unsigned draw = 0; draw < DrawCount; ++draw)
			{
				Uniforms(ShaderStage::Vertex, vertex, Light_Constants(draw));
				device->Draw({3, draw * 3});
			}
		return End();
	}

	std::unique_ptr<Device> device;
	TextureId target;
};

bool Anything_Drawn(const std::vector<std::uint8_t> &pixels, std::uint32_t column)
{
	for (std::uint32_t y = 0; y < Height; ++y)
		if (pixels[(y * Width + column) * 4 + 2] != 0)
			return true;
	return false;
}

TEST(RenderInstanceUniforms, MergedDrawEqualsSeparateDraws)
{
	for (const Route route : {Route::SpirvWriter, Route::GlslText})
	{
		Scene separate;
		const auto expected = separate.Separate(route);
		Scene merged;
		const auto actual = merged.Merged(route);
		for (unsigned draw = 0; draw < DrawCount; ++draw)
			EXPECT_TRUE(Anything_Drawn(expected, draw * Width / DrawCount)) << "draw " << draw;
		EXPECT_NE(expected[(Height - 1) * Width * 4 + 2], expected[((Height - 1) * Width + Width / DrawCount) * 4 + 2]);
		EXPECT_EQ(expected, actual);
	}
}

TEST(RenderInstanceUniforms, MergedSkinsDifferingOnlyInARelativelyReadLightEqualSeparateDraws)
{
	for (const Route route : {Route::SpirvWriter, Route::GlslText})
	{
		Scene separate;
		const auto expected = separate.Lights(route, false);
		Scene merged;
		EXPECT_EQ(expected, merged.Lights(route, true));
		const std::size_t row = (Height - 1) * Width;
		EXPECT_NE(expected[row * 4 + 2], 0);
		EXPECT_NE(expected[row * 4 + 2], expected[(row + Width / DrawCount) * 4 + 2]);
	}
}

TEST(RenderInstanceUniforms, SingleDrawPlainProgramUnchanged)
{
	Scene scene;
	const Program vertex = scene.Create(VertexTokens, {}, Route::SpirvWriter);
	const Program pixel = scene.Create(PixelTokens, {}, Route::SpirvWriter);
	const PipelineId pipeline = scene.Pipeline(vertex, pixel);
	const auto draw = [&](bool bound) {
		scene.Begin();
		scene.device->Set_Pipeline(pipeline);
		const auto triangle = Triangle();
		const auto vertices = scene.Copy(BufferUsage::Vertex, triangle.data(), sizeof(triangle));
		const VertexBufferBinding binding{vertices.buffer, vertices.offset};
		scene.device->Set_Vertex_Buffers(0, &binding, 1);
		scene.Uniforms(ShaderStage::Vertex, vertex, Vertex_Constants(1));
		scene.Uniforms(ShaderStage::Pixel, pixel, Pixel_Constants(1));
		if (bound)
		{
			const std::array<float, 16> noise{9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9};
			const auto block = scene.Copy(BufferUsage::Uniform, noise.data(), sizeof(noise));
			scene.device->Set_Instance_Uniforms(ShaderStage::Vertex, {block.buffer, block.offset, sizeof(noise)});
			scene.device->Set_Instance_Uniforms(ShaderStage::Pixel, {block.buffer, block.offset, sizeof(noise)});
		}
		scene.device->Draw({3});
		return scene.End();
	};
	const auto plain = draw(false);
	EXPECT_TRUE(Anything_Drawn(plain, Width / DrawCount));
	EXPECT_EQ(plain, draw(true));
}

TEST(RenderInstanceUniforms, SequenceCountsDraws)
{
	Scene scene;
	const Program vertex = scene.Create(VertexTokens, {}, Route::SpirvWriter);
	const Program pixel = scene.Create(PixelTokens, {}, Route::SpirvWriter);
	const PipelineId pipeline = scene.Pipeline(vertex, pixel);
	scene.Begin();
	scene.device->Set_Pipeline(pipeline);
	const auto triangle = Triangle();
	const std::array<std::uint32_t, 3> order{0, 1, 2};
	const auto vertices = scene.Copy(BufferUsage::Vertex, triangle.data(), sizeof(triangle));
	const auto indices = scene.Copy(BufferUsage::Index, order.data(), sizeof(order));
	const VertexBufferBinding binding{vertices.buffer, vertices.offset};
	scene.device->Set_Vertex_Buffers(0, &binding, 1);
	scene.Uniforms(ShaderStage::Vertex, vertex, Vertex_Constants(0));
	scene.Uniforms(ShaderStage::Pixel, pixel, Pixel_Constants(0));
	const std::uint64_t start = scene.device->Draw_Sequence();
	scene.device->Draw({3});
	EXPECT_EQ(scene.device->Draw_Sequence(), start + 1);
	EXPECT_FALSE(scene.device->Try_Draw_Indexed({3}));
	EXPECT_EQ(scene.device->Draw_Sequence(), start + 1);
	scene.device->Set_Index_Buffer(indices.buffer, indices.offset, IndexFormat::UInt32);
	EXPECT_TRUE(scene.device->Try_Draw_Indexed({3}));
	scene.device->Draw_Indexed({3});
	EXPECT_EQ(scene.device->Draw_Sequence(), start + 3);
	scene.End();
}
}
