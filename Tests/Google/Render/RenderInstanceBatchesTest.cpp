#include "RenderInstanceScene.h"

#include "RenderSkinGeometry.h"
#include "RenderSortBatches.h"

#include <random>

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

	void Add(unsigned member, TextureBinding texture = {}, PipelineId pipelineOverride = {}, bool ordered = false, bool inPlace = false, std::uint64_t uniformStamp = 0)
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
		draw.uniformStamp = uniformStamp;
		draw.ordered = ordered;
		if (!inPlace)
		{
			EXPECT_TRUE(batches.Append(draw));
			return;
		}
		const auto records = batches.Open_Record(draw, draw.vertexInstance.size(), draw.pixelInstance.size());
		ASSERT_TRUE(records);
		std::ranges::copy(draw.vertexInstance, records->vertex.begin());
		std::ranges::copy(draw.pixelInstance, records->pixel.begin());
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

TEST(RenderInstanceBatches, UniformStampMergesMatchingStampsAndFallsBackToBytes)
{
	BatchScene fixture(Route::SpirvWriter);
	fixture.scene.Begin();
	fixture.Add(0, {}, {}, false, false, 42);
	fixture.Add(1, {}, {}, false, false, 42);
	fixture.Add(0, {}, {}, false, false, 99);
	fixture.Add(1, {}, {}, false, false, 0);
	const auto result = fixture.Finish();
	EXPECT_EQ(result.counters.instances, 4u);
	EXPECT_EQ(result.counters.draws, 1u);
	EXPECT_TRUE(Anything_Drawn(result.pixels, 2));
}

TEST(RenderInstanceBatches, RecordsWrittenInPlaceDrawTheSameAsCopiedRecords)
{
	const auto render = [](bool inPlace) {
		BatchScene fixture(Route::SpirvWriter);
		fixture.scene.Begin();
		for (unsigned member = 0; member < 4; ++member)
			fixture.Add(member % 2, {}, {}, false, inPlace);
		return fixture.Finish();
	};
	const auto copied = render(false);
	const auto written = render(true);
	EXPECT_EQ(written.counters.instances, 4u);
	EXPECT_EQ(written.counters.draws, 1u);
	EXPECT_EQ(written.pixels, copied.pixels);
}

TEST(RenderInstanceBatches, ReusedStorageCarriesNoMemberIntoTheNextFlush)
{
	BatchScene fixture(Route::SpirvWriter);
	fixture.scene.Begin();
	fixture.Add(0);
	fixture.Add(1);
	const auto first = fixture.Finish();
	EXPECT_TRUE(Anything_Drawn(first.pixels, 10));
	fixture.scene.Begin();
	fixture.Add(0);
	const auto second = fixture.Finish();
	EXPECT_EQ(second.counters.instances, 3u);
	EXPECT_EQ(second.counters.draws, 2u);
	EXPECT_TRUE(Anything_Drawn(second.pixels, 2));
	EXPECT_FALSE(Anything_Drawn(second.pixels, 10));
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

TEST(RenderInstanceBatches, RigidMembersWithDifferentWorldsAreOneDraw)
{
	Scene scene;
	const auto createShader = [&](const char *source, ShaderStage stage) {
		std::string error;
		const auto words = RetailShader::spirvFromGlsl(source, stage == ShaderStage::Pixel, error);
		EXPECT_TRUE(words) << error;
		if (!words)
			return Program{};
		ShaderDesc desc;
		desc.stage = stage;
		desc.spirv = words->data();
		desc.spirvWords = words->size();
		const auto shader = scene.device->Create_Shader(desc, &error);
		EXPECT_TRUE(shader) << error;
		return Program{shader, {}};
	};
	const auto vertex = createShader(R"(#version 450
layout(location = 0) in vec3 point;
layout(std430, set = 0, binding = 37) readonly buffer InstanceRecords { vec4 worlds[]; };
void main() { gl_Position = vec4(point.xy * worlds[gl_InstanceIndex].zw + worlds[gl_InstanceIndex].xy, 0.25, 1.0); }
)", ShaderStage::Vertex);
	const auto pixel = createShader(R"(#version 450
layout(location = 0) out vec4 color;
void main() { color = vec4(1); }
)", ShaderStage::Pixel);
	const auto pipeline = scene.Pipeline(vertex, pixel, {false, {}, true});
	ASSERT_TRUE(pipeline);
	const std::array<Position, 4> corners{{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}};
	const std::array<std::uint16_t, 6> indices{0, 1, 2, 0, 2, 3};
	StaticMesh geometry;
	geometry.vertices = scene.device->Create_Buffer({BufferUsage::Vertex, sizeof(corners), corners.data()});
	geometry.indices = scene.device->Create_Buffer({BufferUsage::Index, sizeof(indices), indices.data()});
	geometry.indexCount = indices.size();
	const std::array<std::array<float, 4>, 2> worlds{{{-1.0f, -1.0f, 0.5f, 2.0f}, {0.5f, -1.0f, 0.5f, 2.0f}}};

	InstanceBatches batches;
	scene.Begin();
	for (const auto &world : worlds)
	{
		InstanceDraw instance;
		instance.state.pipeline = pipeline;
		instance.state.viewport = {0, 0, float(Width), float(Height)};
		instance.mesh = &geometry;
		instance.indexCount = geometry.indexCount;
		instance.vertexInstance = world;
		EXPECT_TRUE(batches.Append(instance));
	}
	EXPECT_TRUE(batches.Flush(*scene.device, {}));
	const auto pixels = scene.End();
	EXPECT_EQ(batches.Counters().instances, 2u);
	EXPECT_EQ(batches.Counters().draws, 1u);
	EXPECT_TRUE(Anything_Drawn(pixels, 1));
	EXPECT_FALSE(Anything_Drawn(pixels, Width / 2));
	EXPECT_TRUE(Anything_Drawn(pixels, Width * 7 / 8));
}

TEST(RenderSortBatchesDevice, JoinedPictureEqualsTheStrictPicture)
{
	Scene scene;
	const auto createShader = [&](const char *source, ShaderStage stage) {
		std::string error;
		const auto words = RetailShader::spirvFromGlsl(source, stage == ShaderStage::Pixel, error);
		EXPECT_TRUE(words) << error;
		if (!words)
			return Program{};
		ShaderDesc desc;
		desc.stage = stage;
		desc.spirv = words->data();
		desc.spirvWords = words->size();
		const auto shader = scene.device->Create_Shader(desc, &error);
		EXPECT_TRUE(shader) << error;
		return Program{shader, {}};
	};
	const auto vertex = createShader(R"(#version 450
layout(location = 0) in vec3 point;
layout(location = 0) out vec4 tint;
layout(std430, set = 0, binding = 37) readonly buffer InstanceRecords { vec4 records[]; };
void main() {
	vec4 rectangle = records[2 * gl_InstanceIndex];
	gl_Position = vec4(rectangle.xy + point.xy * rectangle.zw, 0.25, 1.0);
	tint = records[2 * gl_InstanceIndex + 1];
}
)", ShaderStage::Vertex);
	const auto pixel = createShader(R"(#version 450
layout(location = 0) in vec4 tint;
layout(location = 0) out vec4 color;
void main() { color = tint; }
)", ShaderStage::Pixel);
	ASSERT_TRUE(vertex.shader);
	ASSERT_TRUE(pixel.shader);
	const auto pipeline = scene.Pipeline(vertex, pixel, {false, {}, true});
	ASSERT_TRUE(pipeline);
	const std::array<Position, 4> corners{{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}};
	const std::array<std::uint16_t, 6> indices{0, 1, 2, 0, 2, 3};
	StaticMesh geometry;
	geometry.vertices = scene.device->Create_Buffer({BufferUsage::Vertex, sizeof(corners), corners.data()});
	geometry.indices = scene.device->Create_Buffer({BufferUsage::Index, sizeof(indices), indices.data()});
	geometry.indexCount = indices.size();
	const std::array<StaticMesh, 5> meshes{geometry, geometry, geometry, geometry, geometry};

	std::mt19937 random(3517);
	std::array<std::array<float, 8>, 200> records;
	std::array<SortNode, records.size()> nodes;
	for (std::uint32_t i = 0; i < nodes.size(); ++i)
	{
		const auto width = static_cast<std::uint32_t>(1 + random() % 5);
		const auto height = static_cast<std::uint32_t>(1 + random() % 3);
		const auto x = static_cast<std::int32_t>(random() % (Width - width + 1));
		const auto y = static_cast<std::int32_t>(random() % (Height - height + 1));
		nodes[i] = {float(i), static_cast<std::uint32_t>(random() % meshes.size()), {x, y, width, height}, i};
		records[i] = {2.0f * x / Width - 1.0f, 1.0f - 2.0f * y / Height,
			2.0f * width / Width, -2.0f * height / Height, float(random() % 101) / 100.0f,
			float(random() % 101) / 100.0f, float(random() % 101) / 100.0f, 0.4f};
	}

	const auto draw = [&](std::span<const SortBatch> queue) {
		InstanceBatches batches;
		scene.Begin();
		for (const auto &batch : queue)
		{
			for (const auto payload : batch.payloads)
			{
				InstanceDraw instance;
				instance.state.pipeline = pipeline;
				instance.state.viewport = {0, 0, float(Width), float(Height)};
				instance.mesh = &meshes[batch.key];
				instance.indexCount = geometry.indexCount;
				instance.vertexInstance = records[payload];
				EXPECT_TRUE(batches.Append(instance));
			}
			EXPECT_TRUE(batches.Flush(*scene.device, {}));
		}
		return Result{batches.Counters(), scene.End()};
	};
	std::vector<SortBatch> strict;
	for (const auto &node : nodes)
		strict.push_back({node.key, {node.payload}});
	const auto reference = draw(strict);
	const auto joined = draw(Join_Sorted(nodes, Width, Height));
	EXPECT_EQ(reference.counters.draws, nodes.size());
	EXPECT_EQ(joined.counters.instances, nodes.size());
	EXPECT_LT(joined.counters.draws, reference.counters.draws);
	EXPECT_EQ(joined.pixels, reference.pixels);
	EXPECT_TRUE(Anything_Drawn(joined.pixels, Width / 2));
}

}
