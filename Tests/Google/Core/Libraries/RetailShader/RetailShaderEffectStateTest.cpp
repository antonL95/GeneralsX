#include "RetailShader/EffectState.h"

#include <gtest/gtest.h>

#include <bit>
#include <vector>

namespace
{

using namespace RetailShader;

StateInput constant(uint32_t operation, uint32_t value, uint32_t index = 0)
{
	StateInput input;
	input.operation = operation;
	input.index = index;
	input.words = {value};
	return input;
}

StateInput shader(uint32_t operation)
{
	StateInput input;
	input.operation = operation;
	return input;
}

std::vector<StateInput> withShaders(std::vector<StateInput> states)
{
	states.push_back(shader(146));
	states.push_back(shader(147));
	return states;
}

}

TEST(RetailShaderEffectState, TableNamesTheOperationsTheEffectsUse)
{
	EXPECT_STREQ(effectState(73).name, "D3DRS_COLORWRITEENABLE");
	EXPECT_EQ(effectState(146).stateClass, StateClass::VertexShader);
	EXPECT_EQ(effectState(147).stateClass, StateClass::PixelShader);
	EXPECT_EQ(effectState(164).stateClass, StateClass::Texture);
	EXPECT_EQ(effectState(170).stateClass, StateClass::Sampler);
	EXPECT_EQ(effectState(effectStateCount).stateClass, StateClass::Unknown);
}

TEST(RetailShaderEffectState, BlendDepthAndCullMapOntoPipelineTerms)
{
	const auto record = decodePass(withShaders({constant(13, 1), constant(6, 5), constant(7, 6), constant(0, 1),
		constant(3, 0), constant(9, 4), constant(8, 2), constant(73, 7)}));
	EXPECT_EQ(record.state.blend, true);
	EXPECT_EQ(record.state.sourceColor, BlendFactor::SourceAlpha);
	EXPECT_EQ(record.state.destinationColor, BlendFactor::InverseSourceAlpha);
	EXPECT_EQ(record.state.depthTest, true);
	EXPECT_EQ(record.state.depthWrite, false);
	EXPECT_EQ(record.state.depthCompare, Compare::LessEqual);
	EXPECT_EQ(record.state.cull, CullMode::Front);
	EXPECT_EQ(record.state.writeMask[0], 7);
	EXPECT_FALSE(record.state.writeMask[1].has_value());
	EXPECT_FALSE(record.state.stencilTest.has_value());
	for (const auto &note : record.notes)
		EXPECT_EQ(note.disposition, Disposition::Applied);
}

TEST(RetailShaderEffectState, BothSourceAlphaSetsBothFactors)
{
	const auto record = decodePass(withShaders({constant(6, 13)}));
	EXPECT_EQ(record.state.sourceColor, BlendFactor::InverseSourceAlpha);
	EXPECT_EQ(record.state.destinationColor, BlendFactor::SourceAlpha);
}

TEST(RetailShaderEffectState, AlphaTestFogAndBumpMatrixAreRecorded)
{
	const uint32_t scale = std::bit_cast<uint32_t>(0.05f);
	const auto record = decodePass(withShaders({constant(4, 1), constant(11, 7), constant(10, 0x60), constant(14, 0),
		constant(16, 0xff102030), constant(112, scale, 1), constant(115, scale, 1), constant(119, 0x102, 2)}));
	EXPECT_EQ(record.state.alphaTest, true);
	EXPECT_EQ(record.state.alphaCompare, Compare::GreaterEqual);
	EXPECT_EQ(record.state.alphaReference, 0x60);
	EXPECT_EQ(record.state.fog, false);
	ASSERT_TRUE(record.state.fogColor.has_value());
	EXPECT_FLOAT_EQ((*record.state.fogColor)[0], 16.0f / 255.0f);
	EXPECT_FLOAT_EQ((*record.state.fogColor)[3], 1.0f);
	ASSERT_TRUE(record.state.stages[1].bumpMatrix.has_value());
	EXPECT_FLOAT_EQ((*record.state.stages[1].bumpMatrix)[0], 0.05f);
	EXPECT_FLOAT_EQ((*record.state.stages[1].bumpMatrix)[1], 0.0f);
	EXPECT_FLOAT_EQ((*record.state.stages[1].bumpMatrix)[3], 0.05f);
	EXPECT_EQ(record.state.stages[2].projected, true);
	EXPECT_EQ(record.state.stages[2].transformCount, 2u);
}

TEST(RetailShaderEffectState, ExpressionsAndParametersAreDeferredAndApplyLater)
{
	StateInput expression = constant(13, 0);
	expression.words.clear();
	expression.source = StateSource::Program;
	expression.program = {1, 2, 3};
	auto record = decodePass(withShaders({expression}));
	ASSERT_EQ(record.deferred.size(), 1u);
	EXPECT_EQ(record.notes[0].disposition, Disposition::Deferred);
	EXPECT_FALSE(record.state.blend.has_value());
	EXPECT_TRUE(applyState(record, record.deferred[0].input, 1));
	EXPECT_EQ(record.state.blend, true);
}

TEST(RetailShaderEffectState, SamplerStatesMapOntoSamplerTerms)
{
	StateInput texture;
	texture.operation = 164;
	texture.source = StateSource::Parameter;
	texture.parameter = "BaseTexture";
	std::vector<StateNote> notes;
	std::vector<DeferredState> deferred;
	const auto sampler = decodeSampler(std::vector<StateInput>{texture, constant(165, 1), constant(166, 3), constant(169, 2),
		constant(170, 3), constant(171, 0), constant(174, 8)}, notes, deferred);
	EXPECT_EQ(sampler.texture, "BaseTexture");
	EXPECT_EQ(sampler.addressU, AddressMode::Wrap);
	EXPECT_EQ(sampler.addressV, AddressMode::Clamp);
	EXPECT_EQ(sampler.magFilter, Filter::Linear);
	EXPECT_EQ(sampler.minFilter, Filter::Linear);
	EXPECT_EQ(sampler.anisotropic, true);
	EXPECT_EQ(sampler.mipFilter, MipFilter::None);
	EXPECT_EQ(sampler.maxAnisotropy, 8u);
	EXPECT_TRUE(deferred.empty());
	EXPECT_EQ(notes.size(), 7u);
}

TEST(RetailShaderEffectState, PassLevelSamplerStatesGoToTheirStage)
{
	StateInput texture;
	texture.operation = 164;
	texture.index = 3;
	texture.source = StateSource::Parameter;
	texture.parameter = "WaveTexture";
	const auto record = decodePass(withShaders({texture, constant(165, 3, 3), constant(169, 2, 1)}));
	ASSERT_EQ(record.samplers.size(), 2u);
	EXPECT_EQ(record.samplers[0].first, 3u);
	EXPECT_EQ(record.samplers[0].second.texture, "WaveTexture");
	EXPECT_EQ(record.samplers[0].second.addressU, AddressMode::Clamp);
	EXPECT_EQ(record.samplers[1].first, 1u);
	EXPECT_EQ(record.samplers[1].second.magFilter, Filter::Linear);
}

TEST(RetailShaderEffectState, StatesWithoutAnEquivalentAreReported)
{
	const auto record = decodePass(withShaders({constant(31, 1), constant(2, 1), constant(6, 16), constant(12, 1),
		constant(48, 1)}));
	ASSERT_EQ(record.notes.size(), 7u);
	EXPECT_EQ(record.notes[0].disposition, Disposition::Unsupported);
	EXPECT_EQ(record.notes[1].disposition, Disposition::Unsupported);
	EXPECT_EQ(record.notes[2].disposition, Disposition::Unsupported);
	EXPECT_EQ(record.notes[3].disposition, Disposition::Ignored);
	EXPECT_EQ(record.notes[4].disposition, Disposition::Ignored);
	const auto fixedFunction = decodePass(std::vector<StateInput>{constant(48, 1)});
	EXPECT_EQ(fixedFunction.notes[0].disposition, Disposition::Unsupported);
}

TEST(RetailShaderEffectState, ShaderConstantStatesBecomeRegisterWrites)
{
	StateInput write = constant(156, 0);
	write.index = 5;
	write.words = {1, 2, 3, 4};
	StateInput booleans = constant(149, 1);
	booleans.index = 2;
	const auto record = decodePass(withShaders({write, booleans}));
	ASSERT_EQ(record.state.constants.size(), 2u);
	EXPECT_TRUE(record.state.constants[0].pixel);
	EXPECT_EQ(record.state.constants[0].bank, 'c');
	EXPECT_EQ(record.state.constants[0].first, 5u);
	EXPECT_EQ(record.state.constants[0].words.size(), 4u);
	EXPECT_FALSE(record.state.constants[1].pixel);
	EXPECT_EQ(record.state.constants[1].bank, 'b');
}

TEST(RetailShaderEffectState, ExpressionResultsConvertLikeTheEffectRuntime)
{
	EXPECT_EQ(wordFromResult(ValueType::Int, 6.9f), 6u);
	EXPECT_EQ(wordFromResult(ValueType::Int, -1.5f), 0xffffffffu);
	EXPECT_EQ(wordFromResult(ValueType::Int, 1.0e20f), 0x80000000u);
	EXPECT_EQ(wordFromResult(ValueType::Bool, 0.0f), 0u);
	EXPECT_EQ(wordFromResult(ValueType::Bool, -0.0f), 1u);
	EXPECT_EQ(wordFromResult(ValueType::Bool, 0.25f), 1u);
	EXPECT_EQ(wordFromResult(ValueType::Float, 0.05f), std::bit_cast<uint32_t>(0.05f));
	EXPECT_EQ(convertWord(ValueType::Float, ValueType::Int, 3), std::bit_cast<uint32_t>(3.0f));
	EXPECT_EQ(convertWord(ValueType::Int, ValueType::Bool, 5), 1u);
	EXPECT_EQ(convertWord(ValueType::Int, ValueType::Other, 5), 0u);
}
