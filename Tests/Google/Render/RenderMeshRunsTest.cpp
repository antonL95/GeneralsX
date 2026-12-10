#include "RenderInstanceScene.h"
#include "RenderMeshRuns.h"
#include "RetailShader/FixedDraw.h"
#include "RetailShader/ShaderLibrary.h"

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

	MeshRunDraw State(const Skin &skin)
	{
		vertexConstants = Vertex_Constants(skin.constants);
		pixelConstants = Pixel_Constants(skin.constants);
		pixelConstants.c[0][0] = skin.shared;
		vertexUniforms = vertexConstants.pack(RetailShader::uniformLayout(vertex.shaderInterface));
		pixelUniforms = pixelConstants.pack(RetailShader::uniformLayout(pixel.shaderInterface));
		MeshRunDraw draw;
		draw.state.pipeline = skin.otherState ? other : plain;
		draw.state.instancedPipeline = instanced;
		draw.state.viewport = {0, 0, float(Width), float(Height)};
		draw.vertexUniforms = vertexUniforms;
		draw.pixelUniforms = pixelUniforms;
		draw.vertexInstanced = VertexInstanced;
		draw.pixelInstanced = PixelInstanced;
		draw.vertexInstance = {&vertexConstants.c[4][0], 12};
		draw.pixelInstance = {&pixelConstants.c[1][0], 4};
		return draw;
	}

	VertexBufferBinding Round(const std::vector<float> &offsets)
	{
		std::vector<Position> positions;
		for (const float offset : offsets)
			for (Position position : Triangle())
			{
				position.x += offset;
				positions.push_back(position);
			}
		const auto copy = scene.Copy(BufferUsage::Vertex, positions.data(), positions.size() * sizeof(Position));
		return {copy.buffer, copy.offset};
	}

	bool Draw_Shared(const Skin &skin, VertexBufferBinding round, std::uint32_t base)
	{
		const std::array<std::uint16_t, 3> indices{0, 1, 2};
		return builder.Append_Shared(State(skin), {round, sizeof(Position), base, 0, 3, indices});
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
		MeshRunDraw draw = State(skin);
		const std::array<std::uint32_t, 3> indices{0, 1, 2};
		draw.indices = indices;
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
	RetailShader::Constants vertexConstants, pixelConstants;
	std::vector<std::uint8_t> vertexUniforms, pixelUniforms;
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

std::vector<std::uint8_t> Shared_Separately(const std::vector<unsigned> &order)
{
	std::vector<Skin> skins;
	for (const unsigned draw : order)
		skins.push_back({draw, 0.1f * float(draw)});
	return Separately(skins);
}

TEST(RenderMeshRuns, SharedBufferDrawsJoinInAnyBaseOrder)
{
	for (const std::vector<unsigned> &order : {std::vector<unsigned>{0, 1, 2}, std::vector<unsigned>{2, 0, 1}})
	{
		Runs runs;
		runs.Begin();
		const auto round = runs.Round({0.0f, 0.1f, 0.2f});
		for (const unsigned draw : order)
			EXPECT_TRUE(runs.Draw_Shared({draw}, round, draw * 3));
		const auto actual = runs.End();
		Expect_Counters(runs.counters, 3, 1, 3, 0);
		EXPECT_EQ(actual, Shared_Separately(order));
	}
}

TEST(RenderMeshRuns, SharedOverlappingVerticesSplit)
{
	Runs runs;
	runs.Begin();
	const auto round = runs.Round({0.0f});
	EXPECT_TRUE(runs.Draw_Shared({0}, round, 0));
	EXPECT_TRUE(runs.Draw_Shared({1}, round, 0));
	const auto actual = runs.End();
	Expect_Counters(runs.counters, 2, 0, 0, 2);
	EXPECT_EQ(actual, Separately({{0}, {1}}));
}

TEST(RenderMeshRuns, SharedDrawsNeverJoinAcrossRounds)
{
	Runs runs;
	runs.Begin();
	const auto first = runs.Round({0.0f});
	const auto second = runs.Round({0.1f});
	EXPECT_TRUE(runs.Draw_Shared({0}, first, 0));
	EXPECT_TRUE(runs.Draw_Shared({1}, second, 0));
	const auto actual = runs.End();
	Expect_Counters(runs.counters, 2, 0, 0, 2);
	EXPECT_EQ(actual, Shared_Separately({0, 1}));
}

TEST(RenderMeshRuns, SharedAndArenaRunsStayApart)
{
	Runs runs;
	MeshRunLimits limits;
	limits.indexArenaBytes = 3 * 3 * 4;
	limits.instanceArenaBytes = 3 * 3 * 4;
	runs.Begin(limits);
	const auto round = runs.Round({0.0f, 0.1f, 0.2f});
	EXPECT_TRUE(runs.Draw_Shared({0}, round, 0));
	EXPECT_TRUE(runs.Draw_Shared({1}, round, 3));
	EXPECT_TRUE(runs.Draw({2, 0.2f}));
	EXPECT_TRUE(runs.Draw_Shared({0}, round, 0));
	const auto actual = runs.End();
	Expect_Counters(runs.counters, 4, 1, 2, 2);
	EXPECT_EQ(actual, Shared_Separately({0, 1, 2, 0}));
}

TEST(RenderMeshRuns, ReflectionAndMainArenasDoNotOverlap)
{
	Runs runs;
	runs.Begin();
	const auto reflection = runs.builder.Vertex_Target(3, sizeof(Position));
	ASSERT_FALSE(reflection.empty());
	EXPECT_TRUE(runs.Draw({0}));
	runs.builder.Flush();
	runs.builder.Begin_Frame(*runs.scene.device);
	const auto main = runs.builder.Vertex_Target(3, sizeof(Position));
	ASSERT_FALSE(main.empty());
	EXPECT_TRUE(main.data() >= reflection.data() + reflection.size() || main.data() + main.size() <= reflection.data());
	runs.End();
}

struct LitVertex
{
	Position position;
	float nx, ny, nz;
};

std::vector<std::uint8_t> Lit(bool merged, MeshRunCounters &counters)
{
	using namespace RetailShader;
	Scene scene;
	FixedDrawState state;
	std::uint32_t stride = 0;
	std::string error;
	state.elements = *fvfElements(0x012, stride, error);
	EXPECT_EQ(stride, sizeof(LitVertex));
	for (auto *matrix : {&state.world, &state.view, &state.projection})
		for (unsigned i = 0; i < 4; ++i)
			(*matrix)[i][i] = 1.0f;
	state.stage[0][1] = 2;
	state.stage[0][2] = 0;
	state.stage[0][4] = 2;
	state.stage[0][5] = 0;
	state.stage[1][1] = 1;
	state.render[137] = 1;
	state.lights.resize(1);
	state.lights[0].type = 3;
	state.lights[0].direction[2] = 1.0f;
	std::fill_n(state.lights[0].diffuse, 4, 1.0f);
	const auto vertexKey = fixedVertexKey(state, true, error);
	const auto pixelKey = fixedPixelKey(state, error);
	EXPECT_TRUE(vertexKey && pixelKey) << error;
	Options instancedOptions;
	instancedOptions.instance.floats = fixedInstanceRegisters(state);
	const auto create = [&](const std::optional<Translation> &translation, ShaderStage stage) {
		EXPECT_TRUE(translation) << error;
		ShaderDesc desc;
		desc.stage = stage;
		desc.spirv = translation->spirv.data();
		desc.spirvWords = translation->spirv.size();
		desc.floatRegisters = translation->shaderInterface.floatConstantsUsed;
		const ShaderId shader = scene.device->Create_Shader(desc, &error);
		EXPECT_TRUE(shader) << error;
		return Program{shader, translation->shaderInterface};
	};
	const Program vertex = create(fixedVertexShader(*vertexKey, error), ShaderStage::Vertex);
	const Program instancedVertex = create(fixedVertexShader(*vertexKey, error, instancedOptions), ShaderStage::Vertex);
	const Program pixel = create(fixedPixelShader(*pixelKey, error), ShaderStage::Pixel);
	const auto pipeline = [&](const Program &program) {
		VertexLayoutDesc layout;
		layout.attributes[0] = {0, 0, 0, AttributeFormat::Float3};
		layout.attributes[1] = {1, 0, sizeof(Position), AttributeFormat::Float3};
		layout.attributeCount = 2;
		layout.streams[0].stride = sizeof(LitVertex);
		layout.streamCount = 1;
		if (program.shaderInterface.instanceIndex)
		{
			layout.attributes[2] = {instanceIndexLocation, 1, 0, AttributeFormat::UByte4};
			layout.attributeCount = 3;
			layout.streams[1].stride = 4;
			layout.streamCount = 2;
		}
		PipelineDesc desc;
		desc.vertexShader = program.shader;
		desc.pixelShader = pixel.shader;
		desc.vertexLayout = scene.device->Create_Vertex_Layout(layout);
		desc.targets.colorCount = 1;
		desc.targets.color[0] = PixelFormat::BGRA8;
		desc.raster.cull = CullMode::None;
		desc.depthStencil.depthTest = false;
		desc.depthStencil.depthWrite = false;
		const PipelineId id = scene.device->Create_Pipeline(desc, &error);
		EXPECT_TRUE(id) << error;
		return id;
	};
	const PipelineId plain = pipeline(vertex);
	const PipelineId instanced = pipeline(instancedVertex);
	std::vector<MeshRunRegisters> ranges;
	for (const auto &[first, last] : instancedVertex.shaderInterface.instanceRanges())
		ranges.push_back({first, last - first + 1});

	scene.Begin();
	MeshRunLimits limits;
	if (!merged)
		limits.maxInstances = 1;
	MeshRuns runs;
	runs.Begin_Frame(*scene.device, limits);
	std::vector<LitVertex> vertices;
	for (unsigned draw = 0; draw < DrawCount; ++draw)
		for (const Position &position : Triangle())
			vertices.push_back({position, 0.0f, 0.0f, -1.0f});
	const auto copy = scene.Copy(BufferUsage::Vertex, vertices.data(), vertices.size() * sizeof(LitVertex));
	const std::array<std::uint16_t, 3> indices{0, 1, 2};
	for (unsigned draw = 0; draw < DrawCount; ++draw)
	{
		state.world[3][0] = float(draw) * 2.0f / DrawCount;
		state.material[0][0] = 0.3f * float(draw + 1);
		state.material[0][1] = 0.5f;
		state.material[0][3] = 1.0f;
		Constants vs, ps;
		ShaderLibrary::fixedConstants(state, false, vs, ps);
		const auto vertexUniforms = vs.pack(uniformLayout(vertex.shaderInterface));
		const auto pixelUniforms = ps.pack(uniformLayout(pixel.shaderInterface));
		std::vector<float> values;
		for (unsigned index = 0; index < floatConstantCount; ++index)
			if (instancedVertex.shaderInterface.instanceRegisters.test(index))
				values.insert(values.end(), vs.c[index], vs.c[index] + 4);
		MeshRunDraw run;
		run.state.pipeline = plain;
		run.state.instancedPipeline = instanced;
		run.state.viewport = {0, 0, float(Width), float(Height)};
		run.vertexUniforms = vertexUniforms;
		run.pixelUniforms = pixelUniforms;
		run.vertexInstanced = ranges;
		run.vertexInstance = values;
		EXPECT_TRUE(runs.Append_Shared(run,
			{{copy.buffer, copy.offset}, sizeof(LitVertex), draw * 3, 0, 3, indices}));
	}
	runs.Flush();
	counters = runs.Take_Counters();
	return scene.End();
}

TEST(RenderMeshRuns, FixedFunctionMergedMatchesSeparate)
{
	MeshRunCounters separateCounters, mergedCounters;
	const auto separate = Lit(false, separateCounters);
	const auto merged = Lit(true, mergedCounters);
	Expect_Counters(separateCounters, 3, 0, 0, 3);
	Expect_Counters(mergedCounters, 3, 1, 3, 0);
	for (unsigned draw = 0; draw < DrawCount; ++draw)
		EXPECT_TRUE(Anything_Drawn(merged, draw * Width / DrawCount)) << "draw " << draw;
	const auto red = [&](unsigned draw) { return merged[((Height - 1) * Width + draw * Width / DrawCount) * 4 + 2]; };
	EXPECT_LT(red(0), red(1));
	EXPECT_LT(red(1), red(2));
	EXPECT_EQ(merged, separate);
}
}
