#include "RetailShader/FixedFunction.h"
#include "RetailShader/HandWritten.h"
#include "RetailShader/Translator.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

namespace
{

using namespace RetailShader;

const Options glslang{.spirvWriter = SpirvWriter::Glslang};

const std::vector<uint32_t> positionOnly = {
	0xfffe0101,
	0x00000001, 0xc00f0000, 0x90e40000,
	0x0000ffff,
};

const std::vector<uint32_t> positionOnlyModelTwo = {
	0xfffe0200,
	0x0200001f, 0x80000000, 0x900f0000,
	0x02000001, 0xc00f0000, 0x90e40000,
	0x0000ffff,
};

const std::vector<uint32_t> postCopy = {
	0xffff0101,
	0x00000042, 0xb00f0000,
	0x00000001, 0x800f0000, 0xb0e40000,
	0x0000ffff,
};

TEST(RetailShaderSpirvWriter, OwnWriterIsTheDefault)
{
	EXPECT_EQ(Options{}.spirvWriter, SpirvWriter::Own);
	std::string error;
	const auto translation = translate(positionOnly, Options{}, error);
	ASSERT_TRUE(translation) << error;
	EXPECT_FALSE(translation->spirv.empty());
	EXPECT_FALSE(translation->text.empty());
	const auto glslangRoute = translate(positionOnly, glslang, error);
	ASSERT_TRUE(glslangRoute) << error;
	EXPECT_TRUE(glslangRoute->spirv.empty());
}

const std::vector<uint32_t> pixelColour = {
	0xffff0101,
	0x00000001, 0x800f0000, 0x90e40000,
	0x0000ffff,
};

TEST(RetailShaderSpirvWriter, OwnWriterWritesVertexShaderModelsOneAndTwo)
{
	Options own;
	own.spirvWriter = SpirvWriter::Own;
	for (const auto &tokens : {positionOnly, positionOnlyModelTwo})
	for (const bool clip : {false, true})
	{
		own.clipPlanes = clip;
		std::string error;
		const auto translation = translate(tokens, own, error);
		ASSERT_TRUE(translation) << error;
		ASSERT_GT(translation->spirv.size(), 5u);
		EXPECT_EQ(translation->spirv[0], 0x07230203u);
		EXPECT_EQ(translation->spirv[1], 0x00010000u);
	}
}

const std::vector<uint32_t> pixelConstantModelTwo = {
	0xffff0200,
	0x02000001, 0x800f0800, 0xa0e40000,
	0x0000ffff,
};

const std::vector<uint32_t> pixelColourModelOneFour = {
	0xffff0104,
	0x00000001, 0x800f0000, 0x90e40000,
	0x0000ffff,
};

TEST(RetailShaderSpirvWriter, OwnWriterWritesPixelShaderModelsOneOneAndTwo)
{
	Options own;
	own.spirvWriter = SpirvWriter::Own;
	for (const auto &tokens : {pixelColour, pixelConstantModelTwo})
	{
		std::string error;
		const auto translation = translate(tokens, own, error);
		ASSERT_TRUE(translation) << error;
		ASSERT_GT(translation->spirv.size(), 5u);
		EXPECT_EQ(translation->spirv[0], 0x07230203u);
		EXPECT_TRUE(translation->shaderInterface.pixel);
	}
}

TEST(RetailShaderSpirvWriter, OwnWriterRefusesModelsItDoesNotCoverInsteadOfFallingBack)
{
	Options own;
	own.spirvWriter = SpirvWriter::Own;
	std::string error;
	EXPECT_FALSE(translate(pixelColourModelOneFour, own, error));
	EXPECT_NE(error.find("own SPIR-V writer does not cover ps_1_4"), std::string::npos) << error;
	EXPECT_TRUE(translate(pixelColourModelOneFour, glslang, error)) << error;
}

TEST(RetailShaderSpirvWriter, HandWrittenShadersTakeTheGeneratedWordsOfTheirGlsl)
{
	Options own;
	own.spirvWriter = SpirvWriter::Own;
	std::string error;
	const auto written = translate(postCopy, own, error);
	ASSERT_TRUE(written) << error;
	const auto generated = handWrittenSpirv(written->text);
	ASSERT_TRUE(generated);
	EXPECT_EQ(written->spirv, *generated);
	ASSERT_FALSE(written->spirv.empty());
	EXPECT_EQ(written->spirv.front(), 0x07230203u);
	EXPECT_TRUE(translate(postCopy, glslang, error)->spirv.empty());
	const auto quad = postQuadVertex(own);
	EXPECT_EQ(quad.spirv, handWrittenSpirv(quad.text).value_or(std::vector<uint32_t>{}));
	EXPECT_FALSE(quad.spirv.empty());
	EXPECT_TRUE(postQuadVertex(glslang).spirv.empty());
}

TEST(RetailShaderSpirvWriter, EveryHandWrittenShaderHasGeneratedWords)
{
	const auto shaders = handWrittenShaders();
	EXPECT_EQ(shaders.size(), 18u);
	for (const auto &shader : shaders)
	{
		const auto generated = handWrittenSpirv(shader.translation.text);
		ASSERT_TRUE(generated) << shader.name;
		EXPECT_GT(generated->size(), 5u) << shader.name;
	}
}

TEST(RetailShaderSpirvWriter, GlslWithoutGeneratedWordsIsRefusedNotCompiled)
{
	EXPECT_FALSE(handWrittenSpirv("#version 450\nvoid main() {}\n"));
	auto shaders = handWrittenShaders();
	shaders.front().translation.text += " ";
	EXPECT_FALSE(handWrittenSpirv(shaders.front().translation.text));
}

TEST(RetailShaderSpirvWriter, OwnWriterWritesTheFixedFunctionFormsTheCapturesReach)
{
	Options own;
	own.spirvWriter = SpirvWriter::Own;
	std::string error;
	FixedPixelKey pixel;
	pixel.stages[0].colorOperation = StageOperation::Modulate;
	pixel.stages[0].colorArguments = {StageArgument::Current, StageArgument::Texture, StageArgument::Diffuse};
	pixel.stages[0].alphaOperation = StageOperation::SelectArg1;
	pixel.stages[0].alphaArguments = {StageArgument::Current, StageArgument::Texture, StageArgument::Diffuse};
	const auto pixelShader = fixedPixelShader(pixel, error, own);
	ASSERT_TRUE(pixelShader) << error;
	ASSERT_FALSE(pixelShader->spirv.empty());
	EXPECT_EQ(pixelShader->spirv.front(), 0x07230203u);
	EXPECT_TRUE(fixedPixelShader(pixel, error, glslang)->spirv.empty());
	FixedVertexKey vertex;
	vertex.normal = true;
	vertex.diffuse = true;
	vertex.texcoordSizes[0] = 2;
	vertex.lighting = true;
	vertex.lights[0] = LightKind::Directional;
	vertex.clipPlanes = true;
	const auto vertexShader = fixedVertexShader(vertex, error, own);
	ASSERT_TRUE(vertexShader) << error;
	ASSERT_FALSE(vertexShader->spirv.empty());
	EXPECT_EQ(vertexShader->spirv.front(), 0x07230203u);
}

TEST(RetailShaderSpirvWriter, OwnWriterRefusesFixedFunctionFormsNoCaptureReaches)
{
	Options own;
	own.spirvWriter = SpirvWriter::Own;
	std::string error;
	FixedPixelKey pixel;
	pixel.stages[0].colorOperation = StageOperation::DotProduct3;
	EXPECT_FALSE(fixedPixelShader(pixel, error, own));
	EXPECT_NE(error.find("own SPIR-V writer does not cover fixed function colour operation"), std::string::npos) << error;
	EXPECT_TRUE(fixedPixelShader(pixel, error, glslang)) << error;
	FixedVertexKey vertex;
	vertex.normal = true;
	vertex.lighting = true;
	vertex.lights[0] = LightKind::Spot;
	EXPECT_FALSE(fixedVertexShader(vertex, error, own));
	EXPECT_NE(error.find("point and spot lights"), std::string::npos) << error;
	EXPECT_TRUE(fixedVertexShader(vertex, error, glslang)) << error;
}
}
