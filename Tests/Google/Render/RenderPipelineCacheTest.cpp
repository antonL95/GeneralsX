#include "RenderPipelineCache.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace
{
using Render::PipelineCache;
using Render::PipelineDesc;
using Render::PipelineId;
using Render::Pipeline_Key;

struct CountingDevice
{
	std::uint32_t next = 1;
	std::vector<PipelineDesc> created;
	std::set<std::uint32_t> refusedShaders;

	PipelineCache::CreateFunction Creator()
	{
		return [this](const PipelineDesc &desc, std::string *error) -> PipelineId {
			if (refusedShaders.count(desc.pixelShader.value) != 0)
			{
				if (error)
					*error = "pixel shader " + std::to_string(desc.pixelShader.value) + " refused";
				return {};
			}
			created.push_back(desc);
			return PipelineId{next++};
		};
	}
};

PipelineDesc Opaque()
{
	PipelineDesc desc;
	desc.vertexShader = Render::ShaderId{1};
	desc.pixelShader = Render::ShaderId{2};
	desc.vertexLayout = Render::VertexLayoutId{3};
	desc.targets.color[0] = Render::PixelFormat::BGRA8;
	desc.targets.colorCount = 1;
	desc.targets.depth = Render::PixelFormat::Depth24Stencil8;
	return desc;
}

PipelineDesc Blended()
{
	PipelineDesc desc = Opaque();
	desc.blend[0].enabled = true;
	desc.blend[0].sourceColor = Render::BlendFactor::SourceAlpha;
	desc.blend[0].destinationColor = Render::BlendFactor::InverseSourceAlpha;
	desc.depthStencil.depthWrite = false;
	return desc;
}

PipelineDesc Shadow()
{
	PipelineDesc desc = Opaque();
	desc.pixelShader = Render::ShaderId{4};
	desc.targets.color[0] = Render::PixelFormat::R32Float;
	desc.blend[0].writeMask = 0;
	return desc;
}

using Mutation = std::function<void(PipelineDesc &)>;

std::vector<std::pair<const char *, Mutation>> Every_Field()
{
	std::vector<std::pair<const char *, Mutation>> fields = {
		{"vertexShader", [](PipelineDesc &d) { d.vertexShader.value = 9; }},
		{"pixelShader", [](PipelineDesc &d) { d.pixelShader.value = 9; }},
		{"vertexLayout", [](PipelineDesc &d) { d.vertexLayout.value = 9; }},
		{"topology", [](PipelineDesc &d) { d.topology = Render::Topology::TriangleStrip; }},
		{"alphaToCoverage", [](PipelineDesc &d) { d.alphaToCoverage = true; }},
		{"depthTest", [](PipelineDesc &d) { d.depthStencil.depthTest = false; }},
		{"depthWrite", [](PipelineDesc &d) { d.depthStencil.depthWrite = false; }},
		{"depthCompare", [](PipelineDesc &d) { d.depthStencil.depthCompare = Render::CompareFunction::Greater; }},
		{"stencilTest", [](PipelineDesc &d) { d.depthStencil.stencilTest = true; }},
		{"front.compare", [](PipelineDesc &d) { d.depthStencil.front.compare = Render::CompareFunction::Equal; }},
		{"front.fail", [](PipelineDesc &d) { d.depthStencil.front.fail = Render::StencilOperation::Zero; }},
		{"front.depthFail", [](PipelineDesc &d) { d.depthStencil.front.depthFail = Render::StencilOperation::Zero; }},
		{"front.pass", [](PipelineDesc &d) { d.depthStencil.front.pass = Render::StencilOperation::Zero; }},
		{"back.compare", [](PipelineDesc &d) { d.depthStencil.back.compare = Render::CompareFunction::Equal; }},
		{"back.fail", [](PipelineDesc &d) { d.depthStencil.back.fail = Render::StencilOperation::Zero; }},
		{"back.depthFail", [](PipelineDesc &d) { d.depthStencil.back.depthFail = Render::StencilOperation::Zero; }},
		{"back.pass", [](PipelineDesc &d) { d.depthStencil.back.pass = Render::StencilOperation::Zero; }},
		{"stencilReadMask", [](PipelineDesc &d) { d.depthStencil.stencilReadMask = 0x0f; }},
		{"stencilWriteMask", [](PipelineDesc &d) { d.depthStencil.stencilWriteMask = 0x0f; }},
		{"cull", [](PipelineDesc &d) { d.raster.cull = Render::CullMode::Front; }},
		{"frontFace", [](PipelineDesc &d) { d.raster.frontFace = Render::FrontFace::CounterClockwise; }},
		{"fill", [](PipelineDesc &d) { d.raster.fill = Render::FillMode::Wireframe; }},
		{"depthBias", [](PipelineDesc &d) { d.raster.depthBias = true; }},
		{"depthClip", [](PipelineDesc &d) { d.raster.depthClip = false; }},
		{"clipPlaneMask", [](PipelineDesc &d) { d.raster.clipPlaneMask = 1; }},
		{"colorCount", [](PipelineDesc &d) { d.targets.colorCount = 2; }},
		{"depthFormat", [](PipelineDesc &d) { d.targets.depth = Render::PixelFormat::Depth32Float; }},
		{"samples", [](PipelineDesc &d) { d.targets.samples = 4; }},
	};
	for (std::uint32_t target = 0; target < Render::MaxColorTargets; ++target)
	{
		fields.push_back({"blend.enabled", [target](PipelineDesc &d) { d.blend[target].enabled = true; }});
		fields.push_back({"blend.sourceColor", [target](PipelineDesc &d) { d.blend[target].sourceColor = Render::BlendFactor::SourceAlpha; }});
		fields.push_back({"blend.destinationColor", [target](PipelineDesc &d) { d.blend[target].destinationColor = Render::BlendFactor::One; }});
		fields.push_back({"blend.colorOperation", [target](PipelineDesc &d) { d.blend[target].colorOperation = Render::BlendOperation::Max; }});
		fields.push_back({"blend.sourceAlpha", [target](PipelineDesc &d) { d.blend[target].sourceAlpha = Render::BlendFactor::SourceAlpha; }});
		fields.push_back({"blend.destinationAlpha", [target](PipelineDesc &d) { d.blend[target].destinationAlpha = Render::BlendFactor::One; }});
		fields.push_back({"blend.alphaOperation", [target](PipelineDesc &d) { d.blend[target].alphaOperation = Render::BlendOperation::Max; }});
		fields.push_back({"blend.writeMask", [target](PipelineDesc &d) { d.blend[target].writeMask = Render::ColorWriteRed; }});
		fields.push_back({"targets.color", [target](PipelineDesc &d) { d.targets.color[target] = Render::PixelFormat::RGBA16Float; }});
	}
	return fields;
}

}

TEST(RenderPipelineCache, EveryFieldButTheLabelChangesTheKey)
{
	const PipelineDesc base = Opaque();
	const auto baseKey = Pipeline_Key(base);
	std::set<Render::PipelineKey> keys = {baseKey};
	const auto fields = Every_Field();
	for (const auto &[name, mutate] : fields)
	{
		SCOPED_TRACE(name);
		PipelineDesc changed = base;
		mutate(changed);
		const auto key = Pipeline_Key(changed);
		EXPECT_NE(key, baseKey);
		EXPECT_TRUE(keys.insert(key).second);
	}
	EXPECT_EQ(keys.size(), fields.size() + 1);
	PipelineDesc labelled = base;
	labelled.label = "another name";
	EXPECT_EQ(Pipeline_Key(labelled), baseKey);
}

TEST(RenderPipelineCache, CreatesEachDescriptionOnce)
{
	CountingDevice device;
	PipelineCache cache(device.Creator());
	std::string error;
	const PipelineId first = cache.Get(Opaque(), &error);
	ASSERT_TRUE(first);
	PipelineDesc renamed = Opaque();
	renamed.label = "terrain";
	EXPECT_EQ(cache.Get(renamed, &error).value, first.value);
	EXPECT_NE(cache.Get(Blended(), &error).value, first.value);
	EXPECT_EQ(device.created.size(), 2u);
	EXPECT_EQ(cache.Stats().created, 2u);
	EXPECT_EQ(cache.Stats().hits, 1u);
	EXPECT_EQ(cache.Size(), 2u);
}

TEST(RenderPipelineCache, AFrameAfterWarmUpCreatesNothing)
{
	CountingDevice device;
	PipelineCache cache(device.Creator());
	const std::vector<PipelineDesc> load = {Opaque(), Blended(), Shadow(), Opaque(), Blended()};
	std::vector<std::string> errors;
	EXPECT_EQ(cache.Warm(load, &errors), 3u);
	EXPECT_TRUE(errors.empty());
	EXPECT_EQ(cache.Stats().warmed, 3u);
	EXPECT_EQ(cache.Stats().hits, 0u);
	const auto createdAtLoad = device.created.size();
	std::string error;
	for (const PipelineDesc &draw : {Shadow(), Opaque(), Blended(), Blended(), Opaque()})
		EXPECT_TRUE(cache.Get(draw, &error));
	EXPECT_EQ(device.created.size(), createdAtLoad);
	EXPECT_EQ(cache.Stats().hits, 5u);
	EXPECT_EQ(cache.Warm(load, &errors), 0u);
	EXPECT_EQ(device.created.size(), createdAtLoad);
}

TEST(RenderPipelineCache, WarmUpCreatesInTheOrderGiven)
{
	CountingDevice device;
	PipelineCache cache(device.Creator());
	const std::vector<PipelineDesc> load = {Shadow(), Opaque(), Shadow(), Blended()};
	cache.Warm(load, nullptr);
	ASSERT_EQ(device.created.size(), 3u);
	EXPECT_EQ(Pipeline_Key(device.created[0]), Pipeline_Key(Shadow()));
	EXPECT_EQ(Pipeline_Key(device.created[1]), Pipeline_Key(Opaque()));
	EXPECT_EQ(Pipeline_Key(device.created[2]), Pipeline_Key(Blended()));
	std::string error;
	EXPECT_EQ(cache.Get(Shadow(), &error).value, 1u);
	EXPECT_EQ(cache.Get(Blended(), &error).value, 3u);
}

TEST(RenderPipelineCache, AFailedDescriptionIsAskedForOnceAndKeepsItsReason)
{
	CountingDevice device;
	device.refusedShaders.insert(4);
	PipelineCache cache(device.Creator());
	std::vector<std::string> errors;
	EXPECT_EQ(cache.Warm(std::vector<PipelineDesc>{Opaque(), Shadow()}, &errors), 1u);
	ASSERT_EQ(errors.size(), 1u);
	EXPECT_EQ(errors[0], "pixel shader 4 refused");
	device.refusedShaders.clear();
	std::string error;
	EXPECT_FALSE(cache.Get(Shadow(), &error));
	EXPECT_EQ(error, "pixel shader 4 refused");
	EXPECT_FALSE(cache.Contains(Shadow()));
	EXPECT_EQ(device.created.size(), 1u);
	EXPECT_EQ(cache.Stats().failures, 1u);
	EXPECT_EQ(cache.Stats().refused, 1u);
}

TEST(RenderPipelineCache, AnUnexplainedFailureGetsAReason)
{
	PipelineCache cache([](const PipelineDesc &, std::string *) { return PipelineId{}; });
	std::string error;
	EXPECT_FALSE(cache.Get(Opaque(), &error));
	EXPECT_EQ(error, "the device created no pipeline");
}
