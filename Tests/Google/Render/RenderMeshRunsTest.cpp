#include "RenderInstanceScene.h"
#include "RenderMeshRuns.h"

namespace
{
using namespace instance_scene;
using namespace Render;

constexpr std::array<MeshRunRegisters, 1> VertexInstanced{{{4, 3}}};
constexpr std::array<MeshRunRegisters, 1> PixelInstanced{{{1, 1}}};

struct Skin
{
	unsigned constants = 0;
	float x = 0.0f;
	float shared = 0.1f;
	bool otherState = false;
};

class Runs
{
public:
	explicit Runs(Route route = Route::SpirvWriter)
		: vertex(scene.Create(VertexTokens, {}, route)), pixel(scene.Create(PixelTokens, {}, route))
	{
		RetailShader::Options vertexOptions;
		vertexOptions.instance.floats.set(4).set(5).set(6);
		vertexOptions.instance.forwardIndex = true;
		RetailShader::Options pixelOptions;
		pixelOptions.instance.floats.set(1);
		instancedVertex = scene.Create(VertexTokens, vertexOptions, route);
		instancedPixel = scene.Create(PixelTokens, pixelOptions, route);
		plain = scene.Pipeline(vertex, pixel);
		other = scene.Pipeline(vertex, pixel);
		instanced = scene.Pipeline(instancedVertex, instancedPixel);
	}

	void Begin(const MeshRunLimits &limits = {})
	{
		scene.Begin();
		builder.Begin_Frame(*scene.device, limits);
	}

	bool Write(const Skin &skin)
	{
		const auto target = builder.Vertex_Target(3, sizeof(Position));
		if (target.size() != sizeof(Position) * 3)
			return false;
		auto triangle = Triangle();
		for (Position &position : triangle)
			position.x += skin.x;
		std::memcpy(target.data(), triangle.data(), target.size());
		return true;
	}

	bool Draw(const Skin &skin)
	{
		if (!Write(skin))
			return false;
		const auto vertexConstants = Vertex_Constants(skin.constants);
		auto pixelConstants = Pixel_Constants(skin.constants);
		pixelConstants.c[0][0] = skin.shared;
		const auto vertexUniforms = vertexConstants.pack(RetailShader::uniformLayout(vertex.shaderInterface));
		const auto pixelUniforms = pixelConstants.pack(RetailShader::uniformLayout(pixel.shaderInterface));
		MeshRunDraw draw;
		draw.state.pipeline = skin.otherState ? other : plain;
		draw.state.instancedPipeline = instanced;
		draw.state.viewport = {0, 0, float(Width), float(Height)};
		const std::array<std::uint32_t, 3> indices{0, 1, 2};
		draw.indices = indices;
		draw.vertexUniforms = vertexUniforms;
		draw.pixelUniforms = pixelUniforms;
		draw.vertexInstanced = VertexInstanced;
		draw.pixelInstanced = PixelInstanced;
		draw.vertexInstance = {&vertexConstants.c[4][0], 12};
		draw.pixelInstance = {&pixelConstants.c[1][0], 4};
		return builder.Append(draw);
	}

	std::vector<std::uint8_t> End()
	{
		builder.Flush();
		counters = builder.Take_Counters();
		return scene.End();
	}

	Scene scene;
	Program vertex, pixel, instancedVertex, instancedPixel;
	PipelineId plain, other, instanced;
	MeshRuns builder;
	MeshRunCounters counters;
};

std::vector<std::uint8_t> Separately(const std::vector<Skin> &skins, Route route = Route::SpirvWriter)
{
	Runs runs(route);
	MeshRunLimits limits;
	limits.maxInstances = 1;
	runs.Begin(limits);
	for (const Skin &skin : skins)
		EXPECT_TRUE(runs.Draw(skin));
	return runs.End();
}

std::vector<std::uint8_t> Together(Runs &runs, const std::vector<Skin> &skins, const MeshRunLimits &limits = {})
{
	runs.Begin(limits);
	for (const Skin &skin : skins)
		EXPECT_TRUE(runs.Draw(skin));
	return runs.End();
}

void Expect_Counters(const MeshRunCounters &counters, unsigned draws, unsigned runs, unsigned merged, unsigned single)
{
	EXPECT_EQ(counters.draws, draws);
	EXPECT_EQ(counters.runs, runs);
	EXPECT_EQ(counters.mergedDraws, merged);
	EXPECT_EQ(counters.single, single);
	EXPECT_EQ(counters.foreign, 0u);
	EXPECT_EQ(counters.failed, 0u);
}

TEST(RenderMeshRuns, ConsecutiveEqualKeysJoin)
{
	for (const Route route : {Route::SpirvWriter, Route::GlslText})
	{
		const std::vector<Skin> skins{{0}, {1}, {2}};
		Runs runs(route);
		const auto actual = Together(runs, skins);
		Expect_Counters(runs.counters, 3, 1, 3, 0);
		for (unsigned draw = 0; draw < DrawCount; ++draw)
			EXPECT_TRUE(Anything_Drawn(actual, draw * Width / DrawCount)) << "draw " << draw;
		EXPECT_EQ(actual, Separately(skins, route));
	}
}

TEST(RenderMeshRuns, DifferentPipelineSplitsRunInOrder)
{
	const std::vector<Skin> skins{{0}, {1}, {2, 0.0f, 0.1f, true}, {0}};
	Runs runs;
	const auto actual = Together(runs, skins);
	Expect_Counters(runs.counters, 4, 1, 2, 2);
	EXPECT_EQ(actual, Separately(skins));
}

TEST(RenderMeshRuns, SharedRegisterDifferenceSplits)
{
	const std::vector<Skin> skins{{0}, {1, 0.0f, 0.5f}};
	Runs runs;
	const auto actual = Together(runs, skins);
	Expect_Counters(runs.counters, 2, 0, 0, 2);
	EXPECT_EQ(actual, Separately(skins));
}

TEST(RenderMeshRuns, IndicesRebasedPerDraw)
{
	const std::vector<Skin> skins{{0, 0.0f}, {0, 2.0f / DrawCount}, {0, 4.0f / DrawCount}};
	Runs runs;
	const auto actual = Together(runs, skins);
	Expect_Counters(runs.counters, 3, 1, 3, 0);
	for (unsigned draw = 0; draw < DrawCount; ++draw)
		EXPECT_TRUE(Anything_Drawn(actual, draw * Width / DrawCount)) << "draw " << draw;
	EXPECT_EQ(actual, Separately(skins));
}

TEST(RenderMeshRuns, LimitsCloseTheRun)
{
	const std::vector<Skin> three{{0}, {1}, {2}};
	{
		Runs runs;
		MeshRunLimits limits;
		limits.instanceRunBytes = 2 * 3 * 16;
		EXPECT_EQ(Together(runs, three, limits), Separately(three));
		Expect_Counters(runs.counters, 3, 1, 2, 1);
	}
	{
		Runs runs;
		MeshRunLimits limits;
		limits.vertexArenaBytes = 2 * 3 * sizeof(Position);
		EXPECT_EQ(Together(runs, three, limits), Separately(three));
		Expect_Counters(runs.counters, 3, 1, 2, 1);
	}
	{
		Runs runs;
		MeshRunLimits limits;
		limits.indexArenaBytes = 2 * 3 * 4;
		EXPECT_EQ(Together(runs, three, limits), Separately(three));
		Expect_Counters(runs.counters, 3, 1, 2, 1);
	}
	{
		Runs runs;
		MeshRunLimits limits;
		limits.instanceArenaBytes = 2 * 3 * 4;
		EXPECT_EQ(Together(runs, three, limits), Separately(three));
		Expect_Counters(runs.counters, 3, 1, 2, 1);
	}
	{
		Runs runs;
		Together(runs, std::vector<Skin>(256));
		Expect_Counters(runs.counters, 256, 1, 255, 1);
	}
}

TEST(RenderMeshRuns, RefusalRollsBackArenas)
{
	Runs runs;
	runs.Begin();
	EXPECT_TRUE(runs.Draw({0}));
	EXPECT_TRUE(runs.Write({2, 1.0f}));
	const auto refused = runs.builder.Vertex_Target(3, sizeof(Position)).data();
	EXPECT_TRUE(runs.Write({1}));
	EXPECT_EQ(runs.builder.Vertex_Target(3, sizeof(Position)).data(), refused);
	EXPECT_TRUE(runs.Draw({1}));
	const auto actual = runs.End();
	Expect_Counters(runs.counters, 2, 1, 2, 0);
	EXPECT_EQ(actual, Separately({{0}, {1}}));
}

TEST(RenderMeshRuns, ForeignDrawCounted)
{
	Runs runs;
	runs.Begin();
	EXPECT_TRUE(runs.Draw({0}));
	runs.scene.device->Set_Pipeline(runs.plain);
	const auto triangle = Triangle();
	const auto vertices = runs.scene.Copy(BufferUsage::Vertex, triangle.data(), sizeof(triangle));
	const VertexBufferBinding binding{vertices.buffer, vertices.offset};
	runs.scene.device->Set_Vertex_Buffers(0, &binding, 1);
	runs.scene.Uniforms(ShaderStage::Vertex, runs.vertex, Vertex_Constants(2));
	runs.scene.Uniforms(ShaderStage::Pixel, runs.pixel, Pixel_Constants(2));
	runs.scene.device->Draw({3});
	runs.End();
	EXPECT_EQ(runs.counters.foreign, 1u);
}

TEST(RenderMeshRuns, SingleDrawUsesPlainProgram)
{
	Runs runs;
	runs.instanced = {};
	const auto actual = Together(runs, {{1}});
	Expect_Counters(runs.counters, 1, 0, 0, 1);
	EXPECT_TRUE(Anything_Drawn(actual, Width / DrawCount));
}
}
