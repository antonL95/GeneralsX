#include "RetailShader/Translator.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

namespace
{

using namespace RetailShader;

const std::vector<uint32_t> positionOnly = {
	0xfffe0101,
	0x00000001, 0xc00f0000, 0x90e40000,
	0x0000ffff,
};

const std::vector<uint32_t> postCopy = {
	0xffff0101,
	0x00000042, 0xb00f0000,
	0x00000001, 0x800f0000, 0xb0e40000,
	0x0000ffff,
};

TEST(RetailShaderSpirvWriter, GlslangStaysTheDefault)
{
	std::string error;
	const auto translation = translate(positionOnly, Options{}, error);
	ASSERT_TRUE(translation) << error;
	EXPECT_TRUE(translation->spirv.empty());
	EXPECT_FALSE(translation->text.empty());
}

TEST(RetailShaderSpirvWriter, OwnWriterNeverFallsBackToGlslang)
{
	Options own;
	own.spirvWriter = SpirvWriter::Own;
	std::string error;
	const auto translation = translate(positionOnly, own, error);
	if (translation)
		EXPECT_FALSE(translation->spirv.empty());
	else
		EXPECT_NE(error.find("own SPIR-V writer"), std::string::npos) << error;
}

TEST(RetailShaderSpirvWriter, HandWrittenShadersRefuseTheOwnWriterForNow)
{
	Options own;
	own.spirvWriter = SpirvWriter::Own;
	std::string error;
	EXPECT_FALSE(translate(postCopy, own, error));
	EXPECT_NE(error.find("hand written"), std::string::npos) << error;
	EXPECT_TRUE(translate(postCopy, Options{}, error)) << error;
}

}
