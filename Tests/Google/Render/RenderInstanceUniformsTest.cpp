#include "RenderInstanceScene.h"

namespace
{
using namespace instance_scene;
using namespace Render;

std::vector<std::uint8_t> Separate(Scene &scene, Route route)
{
	const Program vertex = scene.Create(VertexTokens, {}, route);
	const Program pixel = scene.Create(PixelTokens, {}, route);
	const PipelineId pipeline = scene.Pipeline(vertex, pixel);
	scene.Begin();
	scene.device->Set_Pipeline(pipeline);
	const auto triangle = Triangle();
	const auto vertices = scene.Copy(BufferUsage::Vertex, triangle.data(), sizeof(triangle));
	const VertexBufferBinding binding{vertices.buffer, vertices.offset};
	scene.device->Set_Vertex_Buffers(0, &binding, 1);
	for (unsigned draw = 0; draw < DrawCount; ++draw)
	{
		scene.Uniforms(ShaderStage::Vertex, vertex, Vertex_Constants(draw));
		scene.Uniforms(ShaderStage::Pixel, pixel, Pixel_Constants(draw));
		scene.device->Draw({3});
	}
	return scene.End();
}

std::vector<std::uint8_t> Merged(Scene &scene, Route route)
{
	RetailShader::Options vertexOptions;
	vertexOptions.instance.floats.set(4).set(5).set(6);
	vertexOptions.instance.forwardIndex = true;
	RetailShader::Options pixelOptions;
	pixelOptions.instance.floats.set(1);
	const Program vertex = scene.Create(VertexTokens, vertexOptions, route);
	const Program pixel = scene.Create(PixelTokens, pixelOptions, route);
	EXPECT_EQ(vertex.shaderInterface.instanceSlots, 3u);
	EXPECT_EQ(pixel.shaderInterface.instanceSlots, 1u);
	const PipelineId pipeline = scene.Pipeline(vertex, pixel);
	scene.Begin();
	scene.device->Set_Pipeline(pipeline);
	std::vector<Position> positions;
	std::vector<std::array<std::uint8_t, 4>> indices;
	for (unsigned draw = 0; draw < DrawCount; ++draw)
		for (const Position &position : Triangle())
		{
			positions.push_back(position);
			indices.push_back({std::uint8_t(draw), 0, 0, 0});
		}
	const auto vertices = scene.Copy(BufferUsage::Vertex, positions.data(), positions.size() * sizeof(Position));
	const auto instances = scene.Copy(BufferUsage::Vertex, indices.data(), indices.size() * 4);
	const std::array<VertexBufferBinding, 2> bindings{{{vertices.buffer, vertices.offset},
		{instances.buffer, instances.offset}}};
	scene.device->Set_Vertex_Buffers(0, bindings.data(), 2);
	scene.Uniforms(ShaderStage::Vertex, vertex, Vertex_Constants(0));
	scene.Uniforms(ShaderStage::Pixel, pixel, Pixel_Constants(0));
	scene.Instance_Uniforms(ShaderStage::Vertex, vertex, false);
	scene.Instance_Uniforms(ShaderStage::Pixel, pixel, true);
	scene.device->Draw({std::uint32_t(positions.size())});
	return scene.End();
}

std::vector<std::uint8_t> Lights(Scene &scene, Route route, bool merged)
{
	RetailShader::Options options;
	if (merged)
		options.instance.floats.set(4).set(5).set(6);
	const Program vertex = scene.Create(RelativeVertexTokens, options, route);
	const Program pixel = scene.Create(PixelTokens, {}, route);
	EXPECT_EQ(vertex.shaderInterface.instanceSlots, merged ? 3u : 0u);
	const PipelineId pipeline = scene.Pipeline(vertex, pixel);
	scene.Begin();
	scene.device->Set_Pipeline(pipeline);
	std::vector<Position> positions;
	std::vector<std::array<std::uint8_t, 4>> indices;
	for (unsigned draw = 0; draw < DrawCount; ++draw)
		for (Position position : Triangle())
		{
			position.x += float(draw) * 2.0f / DrawCount;
			positions.push_back(position);
			indices.push_back({std::uint8_t(draw), 0, 0, 0});
		}
	const auto vertices = scene.Copy(BufferUsage::Vertex, positions.data(), positions.size() * sizeof(Position));
	const auto instances = scene.Copy(BufferUsage::Vertex, indices.data(), indices.size() * 4);
	const std::array<VertexBufferBinding, 2> bindings{{{vertices.buffer, vertices.offset},
		{instances.buffer, instances.offset}}};
	scene.device->Set_Vertex_Buffers(0, bindings.data(), merged ? 2 : 1);
	scene.Uniforms(ShaderStage::Pixel, pixel, Pixel_Constants(0));
	if (merged)
	{
		scene.Uniforms(ShaderStage::Vertex, vertex, Light_Constants(0));
		std::vector<float> block;
		for (unsigned draw = 0; draw < DrawCount; ++draw)
		{
			const auto constants = Light_Constants(draw);
			block.insert(block.end(), &constants.c[4][0], &constants.c[7][0]);
		}
		constexpr std::uint32_t bound = 1024 * 16;
		const auto allocation = scene.Copy(BufferUsage::Uniform, block.data(), block.size() * sizeof(float), bound);
		scene.device->Set_Instance_Uniforms(ShaderStage::Vertex, {allocation.buffer, allocation.offset, bound});
		scene.device->Draw({std::uint32_t(positions.size())});
	}
	else
		for (unsigned draw = 0; draw < DrawCount; ++draw)
		{
			scene.Uniforms(ShaderStage::Vertex, vertex, Light_Constants(draw));
			scene.device->Draw({3, draw * 3});
		}
	return scene.End();
}

TEST(RenderInstanceUniforms, MergedDrawEqualsSeparateDraws)
{
	for (const Route route : {Route::SpirvWriter, Route::GlslText})
	{
		Scene separate;
		const auto expected = Separate(separate, route);
		Scene merged;
		const auto actual = Merged(merged, route);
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
		const auto expected = Lights(separate, route, false);
		Scene merged;
		EXPECT_EQ(expected, Lights(merged, route, true));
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
