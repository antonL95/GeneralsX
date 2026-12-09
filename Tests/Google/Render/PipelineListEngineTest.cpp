#include "W3DDevice/GameClient/W3DLayerRenderCache.h"

#include "RenderDevice.h"
#include "RenderPipelineList.h"
#include "RetailShader/ShaderLibrary.h"
#include "RetailShader/Spirv.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;

struct Scratch
{
	std::filesystem::path folder;

	Scratch()
	{
		folder = std::filesystem::temp_directory_path() /
			("pipeline-list-" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
		std::filesystem::remove_all(folder);
		std::filesystem::create_directories(folder);
	}
	~Scratch() { std::filesystem::remove_all(folder); }
	std::filesystem::path List() const { return folder / "pipelines.list"; }
};

struct Session
{
	std::unique_ptr<Device> device;
	std::unique_ptr<RetailShader::ShaderLibrary> library;
	std::unique_ptr<W3DLayerRenderCache> cache;
	std::vector<PipelineDesc> descs;

	bool Open(const std::filesystem::path &folder, std::string &error)
	{
		device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		if (!device || !device->Caps().shaderPipelines)
			return false;
		library = RetailShader::openShaderLibrary(folder, RetailShader::translateToSpirv, RetailShader::finishWithSpirv).library;
		cache = std::make_unique<W3DLayerRenderCache>(*device);
		return true;
	}

	bool Build(std::string &error)
	{
		RetailShader::FixedDrawState state;
		std::uint32_t stride = 0;
		const auto elements = RetailShader::fvfElements(0x002, stride, error);
		if (!elements)
			return false;
		state.elements = *elements;
		const auto program = library->fixedFor(state, false, error);
		if (!program)
			return false;
		PipelineDesc base;
		base.vertexShader = cache->Shader(ShaderStage::Vertex, program->vertexKey, *program->vertex, "list vertex", &error);
		base.pixelShader = cache->Shader(ShaderStage::Pixel, program->pixelKey, *program->pixel, "list pixel", &error);
		base.vertexLayout = cache->Fvf_Layout(0x002);
		base.targets.color[0] = PixelFormat::BGRA8;
		base.targets.colorCount = 1;
		base.depthStencil.depthTest = false;
		base.depthStencil.depthWrite = false;
		if (!base.vertexShader || !base.pixelShader || !base.vertexLayout)
			return false;
		descs.assign(2, base);
		descs[1].blend[0].enabled = true;
		descs[1].blend[0].sourceColor = BlendFactor::SourceAlpha;
		descs[1].blend[0].destinationColor = BlendFactor::InverseSourceAlpha;
		return true;
	}

	bool CreateAll(std::string &error)
	{
		for (const auto &desc : descs)
			if (!cache->Pipeline(desc, &error))
				return false;
		return true;
	}
};

}

TEST(PipelineListEngineTest, SavedAtCloseWarmedAtOpen)
{
	Scratch scratch;
	std::string error;
	{
		Session first;
		if (!first.Open(scratch.folder, error))
			GTEST_SKIP() << "shader pipelines unavailable: " << error;
		ASSERT_TRUE(first.Build(error)) << error;
		ASSERT_TRUE(first.CreateAll(error)) << error;
		std::size_t saved = 0;
		ASSERT_TRUE(first.cache->Save_List(scratch.List(), saved, error)) << error;
		EXPECT_EQ(saved, 2u);
		ASSERT_TRUE(first.library->save(error)) << error;
	}
	ASSERT_TRUE(std::filesystem::exists(scratch.List()));

	Session second;
	ASSERT_TRUE(second.Open(scratch.folder, error)) << error;
	const W3DPipelineListLoad load = second.cache->Load_List(scratch.List(), *second.library);
	EXPECT_TRUE(load.found);
	EXPECT_EQ(load.loaded, 2u);
	EXPECT_EQ(load.warm.created, 2u);
	EXPECT_EQ(load.warm.unresolved, 0u);
	const std::size_t createdAfterWarm = second.cache->Pipeline_Stats().created;
	ASSERT_TRUE(second.Build(error)) << error;
	ASSERT_TRUE(second.CreateAll(error)) << error;
	EXPECT_EQ(second.cache->Pipeline_Stats().created, createdAfterWarm);
}

TEST(PipelineListEngineTest, ColdWhenListMissingOrStale)
{
	Scratch scratch;
	std::string error;
	Session session;
	if (!session.Open(scratch.folder, error))
		GTEST_SKIP() << "shader pipelines unavailable: " << error;

	W3DPipelineListLoad missing = session.cache->Load_List(scratch.List(), *session.library);
	EXPECT_FALSE(missing.found);
	EXPECT_EQ(missing.warm.created, 0u);
	EXPECT_TRUE(missing.error.empty());

	{
		std::ofstream out(scratch.List(), std::ios::binary);
		out << "not a pipeline list at all";
	}
	W3DPipelineListLoad stale = session.cache->Load_List(scratch.List(), *session.library);
	EXPECT_TRUE(stale.found);
	EXPECT_EQ(stale.loaded, 0u);
	EXPECT_EQ(stale.warm.created, 0u);
	EXPECT_FALSE(stale.error.empty());

	ASSERT_TRUE(session.Build(error)) << error;
	ASSERT_TRUE(session.CreateAll(error)) << error;
	std::size_t saved = 0;
	ASSERT_TRUE(session.cache->Save_List(scratch.List(), saved, error)) << error;
	EXPECT_EQ(saved, 2u);
	const auto reread = Load_Pipeline_List(scratch.List(), RetailShader::translatorVersion, error);
	ASSERT_TRUE(reread) << error;
	EXPECT_EQ(reread->size(), 2u);
}
