#include "RenderPipelineList.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
using Render::PipelineCache;
using Render::PipelineDesc;
using Render::PipelineId;
using Render::PipelineRecipe;
using Render::ShaderStamp;
using Render::VertexLayoutDesc;

constexpr std::uint32_t Content = 3;

struct Pass
{
	ShaderStamp vertex;
	ShaderStamp pixel;
	bool hasPixel = true;
	VertexLayoutDesc layout;
	PipelineDesc state;
};

using Render::Same_Vertex_Layout;

VertexLayoutDesc Layout(std::uint32_t attributes, std::uint32_t stride)
{
	VertexLayoutDesc layout;
	layout.attributeCount = attributes;
	for (std::uint32_t i = 0; i < attributes; ++i)
	{
		layout.attributes[i].location = i;
		layout.attributes[i].offset = i * 12;
		layout.attributes[i].format = i == 0 ? Render::AttributeFormat::Float3 : Render::AttributeFormat::Float2;
	}
	layout.streamCount = 1;
	layout.streams[0].stride = stride;
	return layout;
}

std::vector<Pass> Map_Passes()
{
	std::vector<Pass> passes(5);
	passes[0].vertex = {11, 12, 40, 1};
	passes[0].pixel = {21, 22, 30, 0};
	passes[0].layout = Layout(2, 20);
	passes[0].state.targets.colorCount = 1;
	passes[0].state.targets.color[0] = Render::PixelFormat::BGRA8;
	passes[1] = passes[0];
	passes[1].state.blend[0].enabled = true;
	passes[1].state.blend[0].sourceColor = Render::BlendFactor::SourceAlpha;
	passes[1].state.blend[0].destinationColor = Render::BlendFactor::InverseSourceAlpha;
	passes[1].state.depthStencil.depthWrite = false;
	passes[2] = passes[0];
	passes[2].pixel = {23, 24, 31, 0};
	passes[2].layout = Layout(3, 32);
	passes[2].state.raster.cull = Render::CullMode::Front;
	passes[3] = passes[0];
	passes[3].hasPixel = false;
	passes[3].pixel = {};
	passes[3].state.blend[0].writeMask = 0;
	passes[4] = passes[2];
	passes[4].state.depthStencil.stencilTest = true;
	passes[4].state.depthStencil.front.pass = Render::StencilOperation::Replace;
	return passes;
}

class GameRun
{
public:
	explicit GameRun(std::uint32_t firstId) : NextId(firstId), Cache([this](const PipelineDesc &desc, std::string *) {
		Created.push_back(desc);
		return PipelineId{NextId++};
	}) {}

	Render::ShaderId Compile(const ShaderStamp &stamp)
	{
		const auto found = Shaders.find(stamp);
		if (found != Shaders.end())
			return found->second;
		if (Missing.count(stamp) != 0)
			return {};
		const Render::ShaderId id{NextId++};
		Shaders.emplace(stamp, id);
		Cache.Name_Shader(id, stamp);
		return id;
	}

	Render::VertexLayoutId Layout_For(const VertexLayoutDesc &layout)
	{
		for (const auto &[desc, id] : Layouts)
			if (Same_Vertex_Layout(desc, layout))
				return id;
		const Render::VertexLayoutId id{NextId++};
		Layouts.emplace_back(layout, id);
		Cache.Name_Layout(id, layout);
		return id;
	}

	Render::RecipeWarmResult Warm_From(const std::vector<PipelineRecipe> &recipes)
	{
		return Cache.Warm_Recipes(recipes, [this](const ShaderStamp &stamp) { return Compile(stamp); },
			[this](const VertexLayoutDesc &layout) { return Layout_For(layout); }, nullptr);
	}

	std::size_t Draw(const std::vector<Pass> &passes)
	{
		const std::size_t before = Created.size();
		for (const Pass &pass : passes)
		{
			PipelineDesc desc = pass.state;
			desc.vertexShader = Compile(pass.vertex);
			if (pass.hasPixel)
				desc.pixelShader = Compile(pass.pixel);
			desc.vertexLayout = Layout_For(pass.layout);
			std::string error;
			EXPECT_TRUE(Cache.Get(desc, &error)) << error;
		}
		return Created.size() - before;
	}

	std::uint32_t NextId;
	std::vector<PipelineDesc> Created;
	std::map<ShaderStamp, Render::ShaderId> Shaders;
	std::set<ShaderStamp> Missing;
	std::vector<std::pair<VertexLayoutDesc, Render::VertexLayoutId>> Layouts;
	PipelineCache Cache;
};

class PipelineListFile : public ::testing::Test
{
protected:
	void SetUp() override
	{
		Folder = std::filesystem::temp_directory_path() /
			("pipeline-list-" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
		std::error_code code;
		std::filesystem::remove_all(Folder, code);
		std::filesystem::create_directories(Folder);
		Path = Folder / "pipelines.list";
	}

	void TearDown() override
	{
		std::error_code code;
		std::filesystem::remove_all(Folder, code);
	}

	std::vector<std::uint8_t> Bytes() const
	{
		std::ifstream in(Path, std::ios::binary);
		return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), {});
	}

	void Write(const std::vector<std::uint8_t> &bytes) const
	{
		std::ofstream out(Path, std::ios::binary | std::ios::trunc);
		out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	}

	std::size_t Recorded_Run()
	{
		GameRun first(100);
		const std::size_t created = first.Draw(Map_Passes());
		std::string error;
		EXPECT_TRUE(Render::Save_Pipeline_List(Path, first.Cache.Recipes(), Content, error)) << error;
		return created;
	}

	void Expect_Cold_Fallback(const char *reason)
	{
		std::string error;
		EXPECT_FALSE(Render::Load_Pipeline_List(Path, Content, error));
		EXPECT_NE(error.find(reason), std::string::npos) << error;
		GameRun cold(500);
		EXPECT_EQ(cold.Draw(Map_Passes()), Map_Passes().size());
		EXPECT_TRUE(Render::Save_Pipeline_List(Path, cold.Cache.Recipes(), Content, error)) << error;
		const auto rebuilt = Render::Load_Pipeline_List(Path, Content, error);
		ASSERT_TRUE(rebuilt) << error;
		EXPECT_EQ(rebuilt->size(), Map_Passes().size());
	}

	std::filesystem::path Folder;
	std::filesystem::path Path;
};

}

TEST(RenderPipelineList, AKeyReadsBackIntoTheSameDescription)
{
	for (const Pass &pass : Map_Passes())
	{
		PipelineDesc desc = pass.state;
		desc.vertexShader = Render::ShaderId{7};
		desc.pixelShader = Render::ShaderId{8};
		desc.vertexLayout = Render::VertexLayoutId{9};
		const PipelineDesc back = Render::Pipeline_From_Key(Render::Pipeline_Key(desc));
		EXPECT_EQ(Render::Pipeline_Key(back), Render::Pipeline_Key(desc));
		EXPECT_EQ(back.vertexShader.value, 7u);
		EXPECT_EQ(back.raster.cull, desc.raster.cull);
		EXPECT_EQ(back.blend[0].destinationColor, desc.blend[0].destinationColor);
		EXPECT_EQ(back.depthStencil.front.pass, desc.depthStencil.front.pass);
	}
}

TEST(RenderPipelineList, RecipesNameShadersAndLayoutsByContentNotById)
{
	GameRun run(100);
	run.Draw(Map_Passes());
	const auto &recipes = run.Cache.Recipes();
	ASSERT_EQ(recipes.size(), Map_Passes().size());
	EXPECT_EQ(recipes[0].vertexShader, Map_Passes()[0].vertex);
	EXPECT_EQ(recipes[2].pixelShader, Map_Passes()[2].pixel);
	EXPECT_FALSE(recipes[3].hasPixelShader);
	EXPECT_TRUE(Same_Vertex_Layout(recipes[2].vertexLayout, Map_Passes()[2].layout));
	EXPECT_EQ(Render::Pipeline_From_Key(recipes[0].state).vertexShader.value, 0u);
	EXPECT_EQ(run.Cache.Stats().unrecorded, 0u);
}

TEST(RenderPipelineList, AnUnnamedShaderIsNotRecorded)
{
	GameRun run(100);
	PipelineDesc desc = Map_Passes()[0].state;
	desc.vertexShader = Render::ShaderId{77};
	std::string error;
	EXPECT_TRUE(run.Cache.Get(desc, &error));
	EXPECT_TRUE(run.Cache.Recipes().empty());
	EXPECT_EQ(run.Cache.Stats().unrecorded, 1u);
}

TEST(RenderPipelineList, RecordingStopsAtTheLimit)
{
	GameRun run(1);
	const ShaderStamp vertex = {1, 2, 3, 4};
	const Render::ShaderId id = run.Compile(vertex);
	std::string error;
	for (std::uint32_t i = 0; i <= Render::PipelineRecipeLimit; ++i)
	{
		PipelineDesc desc;
		desc.vertexShader = id;
		desc.depthStencil.stencilReadMask = static_cast<std::uint8_t>(i);
		desc.depthStencil.stencilWriteMask = static_cast<std::uint8_t>(i >> 8);
		desc.raster.clipPlaneMask = static_cast<std::uint8_t>(i >> 16);
		ASSERT_TRUE(run.Cache.Get(desc, &error));
	}
	EXPECT_EQ(run.Cache.Recipes().size(), Render::PipelineRecipeLimit);
	EXPECT_EQ(run.Cache.Stats().unrecorded, 1u);
	const auto bytes = Render::Serialize_Pipeline_List(run.Cache.Recipes(), Content);
	EXPECT_LE(bytes.size(), Render::PipelineListBytes);
}

TEST_F(PipelineListFile, TheSecondRunCreatesEveryPipelineBeforeTheFirstDraw)
{
	EXPECT_EQ(Recorded_Run(), Map_Passes().size());
	std::string error;
	const auto recipes = Render::Load_Pipeline_List(Path, Content, error);
	ASSERT_TRUE(recipes) << error;
	GameRun second(900);
	const auto warmed = second.Warm_From(*recipes);
	EXPECT_EQ(warmed.created, Map_Passes().size());
	EXPECT_EQ(warmed.unresolved, 0u);
	EXPECT_EQ(warmed.failed, 0u);
	EXPECT_EQ(second.Draw(Map_Passes()), 0u);
	EXPECT_EQ(second.Draw(Map_Passes()), 0u);
	EXPECT_EQ(second.Cache.Stats().warmed, Map_Passes().size());
	EXPECT_EQ(second.Cache.Recipes().size(), Map_Passes().size());
}

TEST_F(PipelineListFile, WarmUpKeepsTheRecordedOrder)
{
	Recorded_Run();
	std::string error;
	const auto recipes = Render::Load_Pipeline_List(Path, Content, error);
	ASSERT_TRUE(recipes) << error;
	GameRun second(900);
	second.Warm_From(*recipes);
	ASSERT_EQ(second.Created.size(), Map_Passes().size());
	for (std::size_t i = 0; i < second.Created.size(); ++i)
	{
		PipelineDesc state = second.Created[i];
		state.vertexShader = {};
		state.pixelShader = {};
		state.vertexLayout = {};
		EXPECT_EQ(Render::Pipeline_Key(state), Render::Pipeline_Key(Map_Passes()[i].state)) << i;
	}
}

TEST_F(PipelineListFile, ARecipeWhoseShaderIsGoneIsSkipped)
{
	Recorded_Run();
	std::string error;
	const auto recipes = Render::Load_Pipeline_List(Path, Content, error);
	ASSERT_TRUE(recipes) << error;
	GameRun second(900);
	second.Missing.insert(Map_Passes()[2].pixel);
	const auto warmed = second.Warm_From(*recipes);
	EXPECT_EQ(warmed.unresolved, 2u);
	EXPECT_EQ(warmed.created, Map_Passes().size() - 2);
}

TEST_F(PipelineListFile, ACorruptedListIsIgnoredAndRebuilt)
{
	Recorded_Run();
	auto bytes = Bytes();
	bytes[bytes.size() / 2] ^= 0x40;
	Write(bytes);
	Expect_Cold_Fallback("checksum");
}

TEST_F(PipelineListFile, AnOldContentVersionIsIgnoredAndRebuilt)
{
	GameRun first(100);
	first.Draw(Map_Passes());
	std::string error;
	ASSERT_TRUE(Render::Save_Pipeline_List(Path, first.Cache.Recipes(), Content - 1, error));
	Expect_Cold_Fallback("content version");
}

TEST_F(PipelineListFile, AnOldFormatIsIgnoredAndRebuilt)
{
	Recorded_Run();
	auto bytes = Bytes();
	bytes[4] = static_cast<std::uint8_t>(Render::PipelineListFormat + 1);
	Write(bytes);
	Expect_Cold_Fallback("format");
}

TEST_F(PipelineListFile, ATruncatedListIsIgnoredAndRebuilt)
{
	Recorded_Run();
	auto bytes = Bytes();
	bytes.resize(bytes.size() - 9);
	Write(bytes);
	Expect_Cold_Fallback("size");
}

TEST_F(PipelineListFile, AnOversizedFileIsNotRead)
{
	Write(std::vector<std::uint8_t>(Render::PipelineListBytes + 1, 0));
	Expect_Cold_Fallback("over");
}

TEST_F(PipelineListFile, AMissingListStartsCold)
{
	Expect_Cold_Fallback("no pipeline list");
}

TEST_F(PipelineListFile, AnEmptyFileIsIgnored)
{
	Write({});
	Expect_Cold_Fallback("too short");
}
