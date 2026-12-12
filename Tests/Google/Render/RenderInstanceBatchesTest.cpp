#include "RenderInstanceScene.h"

#include "RenderSkinGeometry.h"

namespace
{

using namespace Render;
using namespace instance_scene;

struct Result
{
	InstanceBatchCounters counters;
	std::vector<std::uint8_t> pixels;
};

struct BatchScene
{
	Program Make_Vertex(Route route, const std::vector<std::uint32_t> &tokens = VertexTokens)
	{
		RetailShader::Options options;
		options.instance.skinned = true;
		options.instance.floats.set(4).set(5).set(6);
		options.instance.forwardIndex = true;
		return scene.Create(tokens, options, route);
	}

	explicit BatchScene(Route route)
	{
		RetailShader::Options pixelOptions;
		pixelOptions.instance.storage = true;
		pixelOptions.instance.floats.set(1);
		vertex = Make_Vertex(route);
		pixel = scene.Create(PixelTokens, pixelOptions, route);
		pipeline = scene.Pipeline(vertex, pixel);
		const auto positions = Triangle();
		const std::array<std::uint16_t, 3> indices{0, 1, 2};
		std::array<SkinVertex, 3> skin{};
		for (std::size_t i = 0; i < skin.size(); ++i)
		{
			skin[i].bones[1] = 1;
			skin[i].weights[0] = 0.5f;
			skin[i].weights[1] = 0.5f;
			skin[i].position1[0] = positions[i].x;
			skin[i].position1[1] = positions[i].y;
			skin[i].position1[2] = positions[i].z;
		}
		mesh.vertices = scene.device->Create_Buffer({BufferUsage::Vertex, sizeof(positions), positions.data()});
		mesh.skin = scene.device->Create_Buffer({BufferUsage::Vertex, sizeof(skin), skin.data()});
		mesh.indices = scene.device->Create_Buffer({BufferUsage::Index, sizeof(indices), indices.data()});
		mesh.indexCount = indices.size();
		mesh.highestBone = 1;
		EXPECT_TRUE(mesh.vertices);
		EXPECT_TRUE(mesh.skin);
		EXPECT_TRUE(mesh.indices);
	}

	void Add(unsigned member, TextureBinding texture = {}, PipelineId pipelineOverride = {}, bool ordered = false)
	{
		const auto vs = Vertex_Constants(member);
		auto ps = Pixel_Constants(member);
		ps.c[1][3] = member == 0 ? 0.0f : -0.5f;
		const auto vertexConstants = Vertex_Constants(0).pack(RetailShader::uniformLayout(vertex.shaderInterface));
		const auto pixelConstants = Pixel_Constants(0).pack(RetailShader::uniformLayout(pixel.shaderInterface));
		InstanceDraw draw;
		draw.state.pipeline = pipelineOverride ? pipelineOverride : pipeline;
		draw.state.textures[0] = texture;
		draw.state.viewport = {0, 0, float(Width), float(Height)};
		draw.mesh = &mesh;
		draw.indexCount = mesh.indexCount;
		draw.vertexUniforms = vertexConstants;
		draw.pixelUniforms = pixelConstants;
		draw.vertexInstance = {&vs.c[4][0], 12};
		draw.pixelInstance = {&ps.c[1][0], 4};
		draw.palette = member % 2 * 2;
		draw.ordered = ordered;
		EXPECT_TRUE(batches.Append(draw));
	}

	Result Finish()
	{
		const std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
		auto half = identity;
		half[3] = 0.125f;
		const std::array rows{identity, identity, half, identity};
		const auto palette = scene.Copy(BufferUsage::Storage, rows.data(), sizeof(rows));
		EXPECT_TRUE(batches.Flush(*scene.device, {palette.buffer, palette.offset, sizeof(rows)}));
		return {batches.Counters(), scene.End()};
	}

	Scene scene;
	Program vertex, pixel;
	PipelineId pipeline;
	StaticMesh mesh;
	InstanceBatches batches;
};

TEST(RenderInstanceBatches, TwoEqualMembersAreOneDraw)
{
	BatchScene fixture(Route::SpirvWriter);
	fixture.scene.Begin();
	fixture.Add(0);
	fixture.Add(0);
	const auto result = fixture.Finish();
	EXPECT_EQ(result.counters.instances, 2u);
	EXPECT_EQ(result.counters.draws, 1u);
	EXPECT_TRUE(Anything_Drawn(result.pixels, 2));
}

TEST(RenderInstanceBatches, AThousandMembersAreOneDraw)
{
	BatchScene fixture(Route::SpirvWriter);
	fixture.scene.Begin();
	for (unsigned i = 0; i < 1000; ++i)
		fixture.Add(i % 2);
	const auto result = fixture.Finish();
	EXPECT_EQ(result.counters.instances, 1000u);
	EXPECT_EQ(result.counters.draws, 1u);
	EXPECT_TRUE(Anything_Drawn(result.pixels, 2));
}

TEST(RenderInstanceBatches, AMemberWithAnotherTextureStartsItsOwnDraw)
{
	BatchScene fixture(Route::SpirvWriter);
	const TextureId texture = fixture.scene.device->Create_Texture({});
	const SamplerId sampler = fixture.scene.device->Create_Sampler({});
	ASSERT_TRUE(texture);
	ASSERT_TRUE(sampler);
	fixture.scene.Begin();
	fixture.Add(0);
	fixture.Add(0, {texture, sampler});
	EXPECT_EQ(fixture.Finish().counters.draws, 2u);
}

TEST(RenderInstanceBatches, SkinnedOwnWriterMatchesTheGlslTwin)
{
	const auto render = [](Route route) {
		BatchScene fixture(route);
		fixture.scene.Begin();
		fixture.Add(0);
		fixture.Add(1);
		return fixture.Finish();
	};
	const auto own = render(Route::SpirvWriter);
	const auto glsl = render(Route::GlslText);
	EXPECT_EQ(own.counters.draws, 1u);
	EXPECT_TRUE(Anything_Drawn(own.pixels, 2));
	EXPECT_TRUE(Anything_Drawn(own.pixels, 10));
	EXPECT_EQ(own.pixels, glsl.pixels);
}

TEST(RenderInstanceBatches, EachMemberKeepsItsColourTintAndOpacity)
{
	BatchScene fixture(Route::SpirvWriter);
	fixture.scene.Begin();
	fixture.Add(0);
	fixture.Add(1);
	const auto result = fixture.Finish();
	const auto atColumn = [&](unsigned column) {
		std::array<std::uint8_t, 4> color{};
		for (unsigned y = 0; y < Height; ++y)
		{
			const std::size_t start = (y * Width + column) * 4;
			if (result.pixels[start + 3] == 0)
				continue;
			std::copy_n(result.pixels.begin() + start, color.size(), color.begin());
			break;
		}
		return color;
	};
	const auto first = atColumn(2);
	const auto second = atColumn(10);
	EXPECT_NEAR(first[0], 64, 1);
	EXPECT_NEAR(first[1], 38, 1);
	EXPECT_NEAR(first[2], 77, 1);
	EXPECT_EQ(first[3], 255);
	EXPECT_NEAR(second[0], 128, 1);
	EXPECT_NEAR(second[1], 77, 1);
	EXPECT_NEAR(second[2], 128, 1);
	EXPECT_NEAR(second[3], 128, 1);
}

TEST(RenderInstanceBatches, TwoPassesOfASkinnedMeshHaveEqualDepth)
{
	BatchScene fixture(Route::SpirvWriter);
	DepthStencilState write;
	write.depthTest = true;
	write.depthWrite = true;
	write.depthCompare = CompareFunction::LessEqual;
	auto equal = write;
	equal.depthWrite = false;
	equal.depthCompare = CompareFunction::Equal;
	const auto writer = fixture.scene.Pipeline(fixture.vertex, fixture.pixel, {false, write});
	auto secondTokens = VertexTokens;
	secondTokens.insert(secondTokens.end() - 1, {0x00000001, 0x800f0000, 0x80e40000});
	const auto vertex = fixture.Make_Vertex(Route::SpirvWriter, secondTokens);
	const auto reader = fixture.scene.Pipeline(vertex, fixture.pixel, {true, equal});
	fixture.scene.Begin(true);
	fixture.Add(0, {}, writer, true);
	const auto once = fixture.Finish();
	fixture.scene.Begin(true);
	fixture.Add(0, {}, writer, true);
	fixture.Add(0, {}, reader, true);
	const auto twice = fixture.Finish();
	ASSERT_EQ(once.pixels.size(), twice.pixels.size());
	std::size_t covered = 0;
	for (std::size_t i = 2; i < once.pixels.size(); i += 4)
	{
		if (!once.pixels[i])
			continue;
		++covered;
		EXPECT_NEAR(twice.pixels[i], once.pixels[i] * 2, 1);
	}
	EXPECT_GT(covered, 0u);
	EXPECT_EQ(twice.counters.draws, 3u);
}

}
