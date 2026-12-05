#include "RetailPass.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace
{

using namespace RetailPass;
using RetailShader::PassRecord;

enum Operation : std::uint32_t
{
	DepthEnable = 0,
	Fill = 1,
	SourceBlend = 6,
	DestinationBlend = 7,
	Cull = 8,
	DepthCompare = 9,
	AlphaReference = 10,
	AlphaCompare = 11,
	Blend = 13,
	Fog = 14,
	FogTable = 17,
	StencilFail = 23,
	StencilDepthFail = 24,
	StencilPass = 25,
	StencilCompare = 26,
	WriteMask = 73,
	BlendOperationState = 75,
	TwoSided = 88,
	BackFail = 89,
	BackDepthFail = 90,
	BackPass = 91,
	BackCompare = 92,
	WriteMask1 = 93,
	WriteMask2 = 94,
	WriteMask3 = 95,
	SrgbWrite = 97,
	SeparateAlpha = 99,
	SourceAlpha = 100,
	DestinationAlpha = 101,
	AlphaOperation = 102,
	TransformFlags = 119,
	AddressU = 165,
	AddressV = 166,
	AddressW = 167,
	BorderColor = 168,
	MagFilter = 169,
	MinFilter = 170,
	MipFilter = 171,
	MaxMipLevel = 173,
	MaxAnisotropy = 174,
	SrgbTexture = 175
};

constexpr std::uint32_t projectedFlag = 0x100;

bool apply(PassRecord &record, std::uint32_t operation, std::uint32_t value, std::uint32_t index = 0)
{
	RetailShader::StateInput input;
	input.operation = operation;
	input.index = index;
	input.words = {value};
	return RetailShader::applyState(record, input, value);
}

std::optional<Render::PipelineDesc> pipeline(std::initializer_list<std::pair<std::uint32_t, std::uint32_t>> states,
	std::vector<Issue> *issues = nullptr)
{
	PassRecord record;
	for (const auto &[operation, value] : states)
		if (!apply(record, operation, value))
			return std::nullopt;
	return pipelineFor(record.state, {}, issues);
}

std::optional<Render::SamplerDesc> sampler(std::initializer_list<std::pair<std::uint32_t, std::uint32_t>> states,
	std::vector<Issue> *issues = nullptr)
{
	PassRecord record;
	for (const auto &[operation, value] : states)
		if (!apply(record, operation, value, 3))
			return std::nullopt;
	if (record.samplers.size() != 1 || record.samplers[0].first != 3)
		return std::nullopt;
	return samplerFor(record.samplers[0].second, {}, issues);
}

template <typename T>
struct Row
{
	std::uint32_t d3d;
	T expected;
};

const Row<Render::BlendFactor> blendFactors[] = {
	{1, Render::BlendFactor::Zero},
	{2, Render::BlendFactor::One},
	{3, Render::BlendFactor::SourceColor},
	{4, Render::BlendFactor::InverseSourceColor},
	{5, Render::BlendFactor::SourceAlpha},
	{6, Render::BlendFactor::InverseSourceAlpha},
	{7, Render::BlendFactor::DestinationAlpha},
	{8, Render::BlendFactor::InverseDestinationAlpha},
	{9, Render::BlendFactor::DestinationColor},
	{10, Render::BlendFactor::InverseDestinationColor},
	{11, Render::BlendFactor::SourceAlphaSaturate},
	{14, Render::BlendFactor::ConstantColor},
	{15, Render::BlendFactor::InverseConstantColor},
};

const Row<Render::BlendOperation> blendOperations[] = {
	{1, Render::BlendOperation::Add},
	{2, Render::BlendOperation::Subtract},
	{3, Render::BlendOperation::ReverseSubtract},
	{4, Render::BlendOperation::Min},
	{5, Render::BlendOperation::Max},
};

const Row<Render::CompareFunction> compares[] = {
	{1, Render::CompareFunction::Never},
	{2, Render::CompareFunction::Less},
	{3, Render::CompareFunction::Equal},
	{4, Render::CompareFunction::LessEqual},
	{5, Render::CompareFunction::Greater},
	{6, Render::CompareFunction::NotEqual},
	{7, Render::CompareFunction::GreaterEqual},
	{8, Render::CompareFunction::Always},
};

const Row<Render::StencilOperation> stencilOperations[] = {
	{1, Render::StencilOperation::Keep},
	{2, Render::StencilOperation::Zero},
	{3, Render::StencilOperation::Replace},
	{4, Render::StencilOperation::IncrementClamp},
	{5, Render::StencilOperation::DecrementClamp},
	{6, Render::StencilOperation::Invert},
	{7, Render::StencilOperation::IncrementWrap},
	{8, Render::StencilOperation::DecrementWrap},
};

const Row<Render::AddressMode> addressModes[] = {
	{1, Render::AddressMode::Wrap},
	{2, Render::AddressMode::Mirror},
	{3, Render::AddressMode::Clamp},
	{4, Render::AddressMode::Border},
	{5, Render::AddressMode::MirrorOnce},
};

const Row<Render::Filter> filters[] = {
	{0, Render::Filter::Nearest},
	{1, Render::Filter::Nearest},
	{2, Render::Filter::Linear},
	{3, Render::Filter::Anisotropic},
};

const Row<Render::MipFilter> mipFilters[] = {
	{0, Render::MipFilter::None},
	{1, Render::MipFilter::Nearest},
	{2, Render::MipFilter::Linear},
	{3, Render::MipFilter::Linear},
};

}

TEST(RetailPassTable, BlendFactorsForColourAndSeparateAlpha)
{
	for (const auto &row : blendFactors)
	{
		SCOPED_TRACE(row.d3d);
		const auto colour = pipeline({{SourceBlend, row.d3d}, {DestinationBlend, row.d3d}});
		ASSERT_TRUE(colour);
		for (const auto &target : colour->blend)
		{
			EXPECT_EQ(target.sourceColor, row.expected);
			EXPECT_EQ(target.destinationColor, row.expected);
			EXPECT_EQ(target.sourceAlpha, row.expected);
			EXPECT_EQ(target.destinationAlpha, row.expected);
		}
		const auto alpha = pipeline({{SeparateAlpha, 1}, {SourceAlpha, row.d3d}, {DestinationAlpha, row.d3d}});
		ASSERT_TRUE(alpha);
		EXPECT_EQ(alpha->blend[0].sourceAlpha, row.expected);
		EXPECT_EQ(alpha->blend[0].destinationAlpha, row.expected);
		EXPECT_EQ(alpha->blend[0].sourceColor, Render::BlendFactor::One);
		EXPECT_EQ(alpha->blend[0].destinationColor, Render::BlendFactor::Zero);
	}
	for (const std::uint32_t invalid : {0u, 16u, 17u})
	{
		SCOPED_TRACE(invalid);
		EXPECT_FALSE(pipeline({{SourceBlend, invalid}}));
		EXPECT_FALSE(pipeline({{DestinationBlend, invalid}}));
	}
	EXPECT_FALSE(pipeline({{DestinationBlend, 12}}));
	EXPECT_FALSE(pipeline({{DestinationBlend, 13}}));
}

TEST(RetailPassTable, BothSourceAlphaFactorsSetSourceAndDestination)
{
	const auto both = pipeline({{SourceBlend, 12}});
	ASSERT_TRUE(both);
	EXPECT_EQ(both->blend[0].sourceColor, Render::BlendFactor::SourceAlpha);
	EXPECT_EQ(both->blend[0].destinationColor, Render::BlendFactor::InverseSourceAlpha);
	const auto inverse = pipeline({{SourceBlend, 13}});
	ASSERT_TRUE(inverse);
	EXPECT_EQ(inverse->blend[0].sourceColor, Render::BlendFactor::InverseSourceAlpha);
	EXPECT_EQ(inverse->blend[0].destinationColor, Render::BlendFactor::SourceAlpha);
}

TEST(RetailPassTable, BlendOperationsForColourAndSeparateAlpha)
{
	for (const auto &row : blendOperations)
	{
		SCOPED_TRACE(row.d3d);
		const auto colour = pipeline({{Blend, 1}, {BlendOperationState, row.d3d}});
		ASSERT_TRUE(colour);
		EXPECT_TRUE(colour->blend[3].enabled);
		EXPECT_EQ(colour->blend[3].colorOperation, row.expected);
		EXPECT_EQ(colour->blend[3].alphaOperation, row.expected);
		const auto alpha = pipeline({{SeparateAlpha, 1}, {AlphaOperation, row.d3d}});
		ASSERT_TRUE(alpha);
		EXPECT_EQ(alpha->blend[0].alphaOperation, row.expected);
		EXPECT_EQ(alpha->blend[0].colorOperation, Render::BlendOperation::Add);
	}
	for (const std::uint32_t invalid : {0u, 6u})
	{
		EXPECT_FALSE(pipeline({{BlendOperationState, invalid}}));
		EXPECT_FALSE(pipeline({{AlphaOperation, invalid}}));
	}
}

TEST(RetailPassTable, CompareFunctionsForDepthStencilAndAlphaTest)
{
	for (const auto &row : compares)
	{
		SCOPED_TRACE(row.d3d);
		const auto oneSided = pipeline({{DepthCompare, row.d3d}, {StencilCompare, row.d3d}});
		ASSERT_TRUE(oneSided);
		EXPECT_EQ(oneSided->depthStencil.depthCompare, row.expected);
		EXPECT_EQ(oneSided->depthStencil.front.compare, row.expected);
		EXPECT_EQ(oneSided->depthStencil.back.compare, row.expected);
		const auto twoSided = pipeline({{TwoSided, 1}, {BackCompare, row.d3d}});
		ASSERT_TRUE(twoSided);
		EXPECT_EQ(twoSided->depthStencil.back.compare, row.expected);
		EXPECT_EQ(twoSided->depthStencil.front.compare, Render::CompareFunction::Always);
		PassRecord record;
		ASSERT_TRUE(apply(record, AlphaCompare, row.d3d));
		RetailShader::FixedState fixed;
		fixedUniformsFor(record.state, fixed);
		EXPECT_EQ(fixed.alphaTest[2], static_cast<float>(row.d3d));
	}
	for (const std::uint32_t invalid : {0u, 9u})
	{
		EXPECT_FALSE(pipeline({{DepthCompare, invalid}}));
		EXPECT_FALSE(pipeline({{StencilCompare, invalid}}));
		EXPECT_FALSE(pipeline({{BackCompare, invalid}}));
		EXPECT_FALSE(pipeline({{AlphaCompare, invalid}}));
	}
}

TEST(RetailPassTable, AlphaReferenceKeepsTheLowByte)
{
	for (const std::uint32_t value : {0u, 0x60u, 0xffu, 0x1ffu})
	{
		PassRecord record;
		ASSERT_TRUE(apply(record, AlphaReference, value));
		RetailShader::FixedState fixed;
		fixedUniformsFor(record.state, fixed);
		EXPECT_EQ(fixed.alphaTest[1], static_cast<float>(value & 0xff));
	}
}

TEST(RetailPassTable, StencilOperationsForEveryFaceSlot)
{
	for (const auto &row : stencilOperations)
	{
		SCOPED_TRACE(row.d3d);
		const auto front = pipeline({{StencilFail, row.d3d}, {StencilDepthFail, row.d3d}, {StencilPass, row.d3d}});
		ASSERT_TRUE(front);
		for (const auto *face : {&front->depthStencil.front, &front->depthStencil.back})
		{
			EXPECT_EQ(face->fail, row.expected);
			EXPECT_EQ(face->depthFail, row.expected);
			EXPECT_EQ(face->pass, row.expected);
		}
		const auto back = pipeline({{TwoSided, 1}, {BackFail, row.d3d}, {BackDepthFail, row.d3d}, {BackPass, row.d3d}});
		ASSERT_TRUE(back);
		EXPECT_EQ(back->depthStencil.back.fail, row.expected);
		EXPECT_EQ(back->depthStencil.back.depthFail, row.expected);
		EXPECT_EQ(back->depthStencil.back.pass, row.expected);
		EXPECT_EQ(back->depthStencil.front.pass, Render::StencilOperation::Keep);
	}
	for (const std::uint32_t invalid : {0u, 9u})
		for (const std::uint32_t operation : {StencilFail, StencilDepthFail, StencilPass, BackFail, BackDepthFail, BackPass})
			EXPECT_FALSE(pipeline({{operation, invalid}}));
}

TEST(RetailPassTable, CullModesKeepClockwiseFrontFaces)
{
	const Row<Render::CullMode> rows[] = {
		{1, Render::CullMode::None},
		{2, Render::CullMode::Front},
		{3, Render::CullMode::Back},
	};
	for (const auto &row : rows)
	{
		const auto desc = pipeline({{Cull, row.d3d}});
		ASSERT_TRUE(desc);
		EXPECT_EQ(desc->raster.cull, row.expected);
		EXPECT_EQ(desc->raster.frontFace, Render::FrontFace::Clockwise);
	}
	EXPECT_FALSE(pipeline({{Cull, 0}}));
	EXPECT_FALSE(pipeline({{Cull, 4}}));
}

TEST(RetailPassTable, FillModesAndPointFillAsAnIssue)
{
	const auto solid = pipeline({{Fill, 3}});
	ASSERT_TRUE(solid);
	EXPECT_EQ(solid->raster.fill, Render::FillMode::Solid);
	const auto wire = pipeline({{Fill, 2}});
	ASSERT_TRUE(wire);
	EXPECT_EQ(wire->raster.fill, Render::FillMode::Wireframe);
	std::vector<Issue> issues;
	const auto point = pipeline({{Fill, 1}}, &issues);
	ASSERT_TRUE(point);
	EXPECT_EQ(point->raster.fill, Render::FillMode::Solid);
	ASSERT_EQ(issues.size(), 1u);
	EXPECT_STREQ(issues[0].state, "FillMode");
	EXPECT_FALSE(pipeline({{Fill, 0}}));
	EXPECT_FALSE(pipeline({{Fill, 4}}));
}

TEST(RetailPassTable, DepthEnableAndTheWBuffer)
{
	EXPECT_FALSE(pipeline({{DepthEnable, 0}})->depthStencil.depthTest);
	EXPECT_TRUE(pipeline({{DepthEnable, 1}})->depthStencil.depthTest);
	EXPECT_FALSE(pipeline({{DepthEnable, 2}}));
}

TEST(RetailPassTable, ColourWriteMasksPerTarget)
{
	const std::uint32_t operations[] = {WriteMask, WriteMask1, WriteMask2, WriteMask3};
	for (std::uint32_t target = 0; target < Render::MaxColorTargets; ++target)
		for (std::uint32_t mask = 0; mask <= 0x1f; ++mask)
		{
			SCOPED_TRACE(target * 100 + mask);
			const auto desc = pipeline({{operations[target], mask | 0xf0}});
			ASSERT_TRUE(desc);
			for (std::uint32_t other = 0; other < Render::MaxColorTargets; ++other)
				EXPECT_EQ(desc->blend[other].writeMask, other == target ? (mask & 0xf) : std::uint32_t{Render::ColorWriteAll});
		}
}

TEST(RetailPassTable, SrgbWritesAreAnIssue)
{
	std::vector<Issue> issues;
	ASSERT_TRUE(pipeline({{SrgbWrite, 0}}, &issues));
	EXPECT_TRUE(issues.empty());
	ASSERT_TRUE(pipeline({{SrgbWrite, 1}}, &issues));
	ASSERT_EQ(issues.size(), 1u);
	EXPECT_STREQ(issues[0].state, "SRGBWriteEnable");
}

TEST(RetailPassTable, FogTableModes)
{
	for (std::uint32_t mode = 0; mode <= 3; ++mode)
	{
		SCOPED_TRACE(mode);
		PassRecord record;
		ASSERT_TRUE(apply(record, Fog, 1));
		ASSERT_TRUE(apply(record, FogTable, mode));
		RetailShader::FixedState fixed;
		fixedUniformsFor(record.state, fixed);
		EXPECT_EQ(fixed.fog[0], static_cast<float>(mode + 1));
		ASSERT_TRUE(apply(record, Fog, 0));
		fixedUniformsFor(record.state, fixed);
		EXPECT_EQ(fixed.fog[0], 0.0f);
	}
	PassRecord record;
	EXPECT_FALSE(apply(record, FogTable, 4));
}

TEST(RetailPassTable, AddressModesForEveryAxis)
{
	for (const auto &row : addressModes)
	{
		SCOPED_TRACE(row.d3d);
		const auto desc = sampler({{AddressU, row.d3d}, {AddressV, row.d3d}, {AddressW, row.d3d}});
		ASSERT_TRUE(desc);
		EXPECT_EQ(desc->addressU, row.expected);
		EXPECT_EQ(desc->addressV, row.expected);
		EXPECT_EQ(desc->addressW, row.expected);
	}
	for (const std::uint32_t invalid : {0u, 6u})
		for (const std::uint32_t operation : {AddressU, AddressV, AddressW})
			EXPECT_FALSE(sampler({{operation, invalid}}));
}

TEST(RetailPassTable, MinificationAndMagnificationFilters)
{
	for (const auto &row : filters)
	{
		SCOPED_TRACE(row.d3d);
		const auto desc = sampler({{MinFilter, row.d3d}, {MagFilter, row.d3d}});
		ASSERT_TRUE(desc);
		EXPECT_EQ(desc->minFilter, row.expected);
		EXPECT_EQ(desc->magFilter, row.expected);
	}
	for (const std::uint32_t invalid : {4u, 5u, 6u, 7u, 8u})
	{
		EXPECT_FALSE(sampler({{MinFilter, invalid}}));
		EXPECT_FALSE(sampler({{MagFilter, invalid}}));
	}
}

TEST(RetailPassTable, MipFilters)
{
	for (const auto &row : mipFilters)
	{
		SCOPED_TRACE(row.d3d);
		const auto desc = sampler({{MipFilter, row.d3d}});
		ASSERT_TRUE(desc);
		EXPECT_EQ(desc->mipFilter, row.expected);
	}
	EXPECT_FALSE(sampler({{MipFilter, 4}}));
	EXPECT_FALSE(sampler({{MipFilter, 6}}));
}

TEST(RetailPassTable, AnisotropyCountsOnlyWithAnAnisotropicFilter)
{
	const Row<std::uint32_t> rows[] = {{0, 1}, {1, 1}, {4, 4}, {8, 8}, {16, 16}};
	for (const auto &row : rows)
	{
		SCOPED_TRACE(row.d3d);
		const auto linear = sampler({{MinFilter, 2}, {MaxAnisotropy, row.d3d}});
		ASSERT_TRUE(linear);
		EXPECT_EQ(linear->maxAnisotropy, row.expected);
		EXPECT_EQ(Render::Effective_Anisotropy(*linear), 1u);
		const auto anisotropic = sampler({{MinFilter, 3}, {MaxAnisotropy, row.d3d}});
		ASSERT_TRUE(anisotropic);
		EXPECT_EQ(Render::Effective_Anisotropy(*anisotropic), row.expected);
		const auto magnified = sampler({{MagFilter, 3}, {MaxAnisotropy, row.d3d}});
		ASSERT_TRUE(magnified);
		EXPECT_EQ(Render::Effective_Anisotropy(*magnified), row.expected);
	}
}

TEST(RetailPassTable, MaxMipLevelIsTheSmallestLod)
{
	for (const std::uint32_t level : {0u, 1u, 3u, 12u})
	{
		const auto desc = sampler({{MaxMipLevel, level}});
		ASSERT_TRUE(desc);
		EXPECT_EQ(desc->minLod, static_cast<float>(level));
		EXPECT_EQ(desc->maxLod, Render::SamplerDesc{}.maxLod);
	}
}

TEST(RetailPassTable, BorderColoursMapToPresetsOrBecomeAnIssue)
{
	const Row<Render::BorderColor> presets[] = {
		{0x00000000u, Render::BorderColor::TransparentBlack},
		{0xff000000u, Render::BorderColor::OpaqueBlack},
		{0xffffffffu, Render::BorderColor::OpaqueWhite},
	};
	for (const auto &row : presets)
	{
		SCOPED_TRACE(row.d3d);
		std::vector<Issue> issues;
		const auto desc = sampler({{BorderColor, row.d3d}}, &issues);
		ASSERT_TRUE(desc);
		EXPECT_EQ(desc->border, row.expected);
		EXPECT_TRUE(issues.empty());
	}
	for (const std::uint32_t other : {0x00ffffffu, 0xffff0000u, 0x80000000u})
	{
		SCOPED_TRACE(other);
		std::vector<Issue> issues;
		const auto desc = sampler({{BorderColor, other}}, &issues);
		ASSERT_TRUE(desc);
		EXPECT_EQ(desc->border, Render::BorderColor::TransparentBlack);
		ASSERT_EQ(issues.size(), 1u);
		EXPECT_STREQ(issues[0].state, "BorderColor");
	}
}

TEST(RetailPassTable, SrgbSamplingIsAnIssue)
{
	std::vector<Issue> issues;
	ASSERT_TRUE(sampler({{SrgbTexture, 0}}, &issues));
	EXPECT_TRUE(issues.empty());
	ASSERT_TRUE(sampler({{SrgbTexture, 1}}, &issues));
	ASSERT_EQ(issues.size(), 1u);
	EXPECT_STREQ(issues[0].state, "SRGBTexture");
}

TEST(RetailPassOptions, LegacyPixelShadersTakeTheBoundKindsAndUnboundStagesAre2D)
{
	BoundStages bound;
	bound.kinds[0] = Render::TextureKind::Texture2D;
	bound.kinds[1] = Render::TextureKind::Cube;
	bound.kinds[3] = Render::TextureKind::Volume;
	bound.kinds[15] = Render::TextureKind::Cube;
	const auto options = optionsFor({}, bound, true);
	EXPECT_EQ(options.textureKinds[0], RetailShader::TextureKind::Texture2D);
	EXPECT_EQ(options.textureKinds[1], RetailShader::TextureKind::Cube);
	EXPECT_EQ(options.textureKinds[2], RetailShader::TextureKind::Texture2D);
	EXPECT_EQ(options.textureKinds[3], RetailShader::TextureKind::Volume);
	EXPECT_EQ(options.textureKinds[15], RetailShader::TextureKind::Cube);
	EXPECT_EQ(options.projectedTextures, 0u);
}

TEST(RetailPassOptions, PassProjectionFlagsOverrideTheBoundStages)
{
	BoundStages bound;
	bound.projected = 0b0000'0101u;
	PassRecord record;
	ASSERT_TRUE(apply(record, TransformFlags, projectedFlag | 4, 1));
	ASSERT_TRUE(apply(record, TransformFlags, 3, 2));
	ASSERT_TRUE(apply(record, TransformFlags, projectedFlag | 3, 7));
	EXPECT_EQ(optionsFor(record.state, bound, true).projectedTextures, 0b1000'0011u);
	EXPECT_EQ(optionsFor({}, bound, true).projectedTextures, 0b0000'0101u);
	bound.projected = 0xffff'ff00u;
	EXPECT_EQ(optionsFor({}, bound, true).projectedTextures, 0u);
}

TEST(RetailPassOptions, OtherShadersKeepTheDefaultKindsAndNoProjection)
{
	BoundStages bound;
	bound.kinds[1] = Render::TextureKind::Volume;
	bound.projected = 0xffu;
	PassRecord record;
	ASSERT_TRUE(apply(record, TransformFlags, projectedFlag | 4, 0));
	RetailShader::Options base;
	base.textureKinds[2] = RetailShader::TextureKind::Cube;
	base.projectedTextures = 0x10u;
	base.clipPlanes = true;
	base.spirvWriter = RetailShader::SpirvWriter::Glslang;
	const auto options = optionsFor(record.state, bound, false, base);
	for (const auto kind : options.textureKinds)
		EXPECT_EQ(kind, RetailShader::TextureKind::Texture2D);
	EXPECT_EQ(options.projectedTextures, 0u);
	EXPECT_TRUE(options.clipPlanes);
	EXPECT_EQ(options.spirvWriter, RetailShader::SpirvWriter::Glslang);
	const auto legacy = optionsFor(record.state, bound, true, base);
	EXPECT_EQ(legacy.textureKinds[1], RetailShader::TextureKind::Volume);
	EXPECT_EQ(legacy.textureKinds[2], RetailShader::TextureKind::Texture2D);
	EXPECT_EQ(legacy.projectedTextures, 0xffu);
	EXPECT_TRUE(legacy.clipPlanes);
}
