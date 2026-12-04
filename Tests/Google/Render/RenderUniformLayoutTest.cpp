#include "RenderDevice.h"

#include <gtest/gtest.h>

namespace
{
using namespace Render;

ShaderDesc Make_Desc(ShaderStage stage, std::uint32_t floats, std::uint32_t ints)
{
	ShaderDesc desc;
	desc.stage = stage;
	desc.floatRegisters = floats;
	desc.intRegisters = ints;
	return desc;
}

TEST(RenderUniformLayout, ClipPlanesFollowTheFixedStageBlock)
{
	const ShaderDesc desc = Make_Desc(ShaderStage::Vertex, 256, 16);
	EXPECT_EQ(Uniform_Int_Offset(desc), 4096u);
	EXPECT_EQ(Uniform_Bool_Offset(desc), 4352u);
	EXPECT_EQ(Uniform_Fixed_Offset(desc), 4368u);
	EXPECT_EQ(Uniform_Clip_Offset(desc), 4368u + 304u);
	EXPECT_EQ(Uniform_Block_Bytes(desc), 4368u + 304u + 96u);
}

TEST(RenderUniformLayout, PixelStageHasNoClipPlanes)
{
	const ShaderDesc desc = Make_Desc(ShaderStage::Pixel, 8, 0);
	EXPECT_EQ(Uniform_Clip_Offset(desc), 128u + 16u + 304u);
	EXPECT_EQ(Uniform_Block_Bytes(desc), Uniform_Clip_Offset(desc));
}

TEST(RenderUniformLayout, EmptyVertexShaderStillCarriesClipPlanes)
{
	const ShaderDesc desc = Make_Desc(ShaderStage::Vertex, 0, 0);
	EXPECT_EQ(Uniform_Block_Bytes(desc), 16u + 304u + 96u);
}

TEST(RenderUniformLayout, ClipBlockIsSixPackedPlanes)
{
	EXPECT_EQ(sizeof(VertexClipUniforms), MaxClipPlanes * 4 * sizeof(float));
	EXPECT_EQ(Uniform_Clip_Offset(Make_Desc(ShaderStage::Vertex, 3, 1)) % 16, 0u);
}
}
