#include "RetailShader/FixedFunction.h"

#include <gtest/gtest.h>

#include <set>
#include <string>

namespace
{

using namespace RetailShader;

const Options glslang{.spirvWriter = SpirvWriter::Glslang};

bool contains(const std::string &text, const std::string &part)
{
	return text.find(part) != std::string::npos;
}

FixedVertexKey unlitTextured()
{
	FixedVertexKey key;
	key.diffuse = true;
	key.texcoordSizes[0] = 2;
	return key;
}

FixedPixelKey modulateStage()
{
	FixedPixelKey key;
	key.stages[0].colorOperation = StageOperation::Modulate;
	key.stages[0].colorArguments = {StageArgument::Current, StageArgument::Texture, StageArgument::Diffuse};
	key.stages[0].alphaOperation = StageOperation::SelectArg1;
	key.stages[0].alphaArguments = {StageArgument::Current, StageArgument::Texture, StageArgument::Diffuse};
	return key;
}

std::string pixelText(const FixedPixelKey &key)
{
	std::string error;
	const auto translation = fixedPixelShader(key, error, glslang);
	EXPECT_TRUE(translation.has_value()) << error;
	return translation ? translation->text : std::string();
}

std::string vertexText(const FixedVertexKey &key)
{
	std::string error;
	const auto translation = fixedVertexShader(key, error, glslang);
	EXPECT_TRUE(translation.has_value()) << error;
	return translation ? translation->text : std::string();
}

}

TEST(RetailShaderFixedFunction, RegisterMapFitsTheVertexBlock)
{
	EXPECT_EQ(FixedRegister::vertexCount, 80u);
	EXPECT_LE(FixedRegister::vertexCount, floatConstantCount);
	EXPECT_EQ(FixedRegister::light, 52u);
}

TEST(RetailShaderFixedFunction, VertexHalfUsesTheSharedBlockAndLegacyVaryings)
{
	std::string error;
	const auto translation = fixedVertexShader(unlitTextured(), error, glslang);
	ASSERT_TRUE(translation) << error;
	EXPECT_EQ(translation->entry, "main");
	EXPECT_FALSE(translation->shaderInterface.pixel);
	EXPECT_EQ(translation->shaderInterface.floatConstantsUsed, FixedRegister::vertexCount);
	EXPECT_TRUE(contains(translation->text, "uniform Constants { vec4 c[80]; uint b; vec4 alphaTest;"));
	ASSERT_EQ(translation->shaderInterface.inputs.size(), 3u);
	EXPECT_EQ(translation->shaderInterface.inputs[1].usage, UsageColor);
	EXPECT_EQ(translation->shaderInterface.inputs[2].usage, UsageTexcoord);
	EXPECT_EQ(translation->shaderInterface.varyings.size(), varyingFog + 1);
	EXPECT_EQ(uniformLayout(translation->shaderInterface).bytes(), 80u * 16 + 16 + uniformFixedBytes);
}

TEST(RetailShaderFixedFunction, PixelHalfSamplesOnlyStagesThatReadTheTexture)
{
	FixedPixelKey key = modulateStage();
	key.stages[1].colorOperation = StageOperation::Modulate;
	key.stages[1].colorArguments = {StageArgument::Current, StageArgument::Current, StageArgument::Factor};
	std::string error;
	const auto translation = fixedPixelShader(key, error, glslang);
	ASSERT_TRUE(translation) << error;
	ASSERT_EQ(translation->shaderInterface.textures.size(), 1u);
	EXPECT_EQ(translation->shaderInterface.textures[0].slot, 0u);
	EXPECT_TRUE(contains(translation->text, "texture(smp0, coordinate.xy)"));
	EXPECT_FALSE(contains(translation->text, "smp1"));
	EXPECT_TRUE(contains(translation->text, "in_l0;"));
	EXPECT_FALSE(contains(translation->text, "in_l1;"));
	EXPECT_TRUE(contains(translation->text, "U.c[0]"));
}

TEST(RetailShaderFixedFunction, EveryColourOperationHasAnExpression)
{
	const std::pair<StageOperation, std::string> cases[] = {
		{StageOperation::SelectArg1, "vec4(tex.xyz, "},
		{StageOperation::SelectArg2, "vec4(diffuse.xyz, "},
		{StageOperation::Modulate, "tex.xyz * diffuse.xyz"},
		{StageOperation::Modulate2x, "2.0 * tex.xyz * diffuse.xyz"},
		{StageOperation::Modulate4x, "4.0 * tex.xyz * diffuse.xyz"},
		{StageOperation::Add, "tex.xyz + diffuse.xyz"},
		{StageOperation::AddSigned, "tex.xyz + diffuse.xyz - 0.5"},
		{StageOperation::AddSigned2x, "2.0 * (tex.xyz + diffuse.xyz - 0.5)"},
		{StageOperation::Subtract, "tex.xyz - diffuse.xyz"},
		{StageOperation::AddSmooth, "tex.xyz + diffuse.xyz - tex.xyz * diffuse.xyz"},
		{StageOperation::BlendDiffuseAlpha, "mix(diffuse.xyz, tex.xyz, diffuse.w)"},
		{StageOperation::BlendTextureAlpha, "mix(diffuse.xyz, tex.xyz, tex.w)"},
		{StageOperation::BlendFactorAlpha, "mix(diffuse.xyz, tex.xyz, U.c[0].w)"},
		{StageOperation::BlendTextureAlphaPremultiplied, "tex.xyz + diffuse.xyz * (1.0 - tex.w)"},
		{StageOperation::BlendCurrentAlpha, "mix(diffuse.xyz, tex.xyz, current.w)"},
		{StageOperation::ModulateAlphaAddColor, "tex.xyz + tex.w * diffuse.xyz"},
		{StageOperation::ModulateColorAddAlpha, "tex.xyz * diffuse.xyz + tex.w"},
		{StageOperation::ModulateInverseAlphaAddColor, "(1.0 - tex.w) * diffuse.xyz + tex.xyz"},
		{StageOperation::ModulateInverseColorAddAlpha, "(1.0 - tex.xyz) * diffuse.xyz + tex.w"},
		{StageOperation::DotProduct3, "dot(tex.xyz * 2.0 - 1.0, diffuse.xyz * 2.0 - 1.0)"},
		{StageOperation::MultiplyAdd, "specular.xyz + tex.xyz * diffuse.xyz"},
		{StageOperation::Lerp, "mix(diffuse.xyz, tex.xyz, specular.xyz)"},
	};
	for (const auto &[operation, expression] : cases)
	{
		FixedPixelKey key = modulateStage();
		key.stages[0].colorOperation = operation;
		key.stages[0].colorArguments = {StageArgument::Specular, StageArgument::Texture, StageArgument::Diffuse};
		const std::string text = pixelText(key);
		EXPECT_TRUE(contains(text, expression)) << static_cast<int>(operation) << "\n" << text;
		EXPECT_TRUE(contains(text, "current = clamp(")) << static_cast<int>(operation);
	}
}

TEST(RetailShaderFixedFunction, ArgumentModifiersAndTempTarget)
{
	FixedPixelKey key = modulateStage();
	key.stages[0].colorArguments = {StageArgument::Current, StageArgument::Texture | StageArgument::Complement,
		StageArgument::Diffuse | StageArgument::AlphaReplicate};
	key.stages[0].resultTemp = true;
	const std::string text = pixelText(key);
	EXPECT_TRUE(contains(text, "(vec4(1.0) - tex).xyz * vec4(diffuse.w).xyz"));
	EXPECT_TRUE(contains(text, "temp = clamp("));
}

TEST(RetailShaderFixedFunction, AlphaOperationsReadAlphaOnly)
{
	FixedPixelKey key = modulateStage();
	key.stages[0].alphaOperation = StageOperation::Modulate;
	key.stages[0].alphaArguments = {StageArgument::Current, StageArgument::Texture, StageArgument::Factor};
	EXPECT_TRUE(contains(pixelText(key), "vec4(tex.w).w * vec4(U.c[0].w).w"));
	key.stages[0].alphaOperation = StageOperation::ModulateAlphaAddColor;
	std::string error;
	EXPECT_FALSE(fixedPixelShader(key, error, glslang));
	EXPECT_TRUE(contains(error, "on alpha"));
}

TEST(RetailShaderFixedFunction, DisabledAlphaKeepsCurrentAlpha)
{
	FixedPixelKey key = modulateStage();
	key.stages[0].alphaOperation = StageOperation::Disable;
	EXPECT_TRUE(contains(pixelText(key), "tex.xyz * diffuse.xyz, current.w)"));
}

TEST(RetailShaderFixedFunction, BumpEnvMapOffsetsTheNextStage)
{
	FixedPixelKey key;
	key.stages[0].colorOperation = StageOperation::BumpEnvMapLuminance;
	key.stages[1] = modulateStage().stages[0];
	std::string error;
	const auto translation = fixedPixelShader(key, error, glslang);
	ASSERT_TRUE(translation) << error;
	EXPECT_TRUE(translation->shaderInterface.usesBumpMatrices);
	EXPECT_EQ(translation->shaderInterface.textures.size(), 2u);
	EXPECT_TRUE(contains(translation->text, "vec3 bumpOffset = vec3(0.0);"));
	EXPECT_TRUE(contains(translation->text, "U.bumpMatrix[0].x * bumpOffset.x + U.bumpMatrix[0].z * bumpOffset.y"));
	EXPECT_TRUE(contains(translation->text, "bumpOffset.z * U.bumpLuminance[0].x + U.bumpLuminance[0].y"));
	key.stages[1].colorOperation = StageOperation::Disable;
	EXPECT_FALSE(fixedPixelShader(key, error, glslang));
}

TEST(RetailShaderFixedFunction, PixelHalfEndsWithSpecularFogAndAlphaTest)
{
	FixedPixelKey key = modulateStage();
	key.specularAdd = true;
	const std::string text = pixelText(key);
	const auto specular = text.find("current.xyz = clamp(current.xyz + specular.xyz");
	const auto fog = text.find("d_fog_factor(in_l10.x, 1.0 / gl_FragCoord.w, 0)");
	const auto alpha = text.find("d_alpha_pass(current.w, 0)");
	ASSERT_NE(specular, std::string::npos);
	ASSERT_NE(fog, std::string::npos);
	ASSERT_NE(alpha, std::string::npos);
	EXPECT_LT(specular, fog);
	EXPECT_LT(fog, alpha);
}

TEST(RetailShaderFixedFunction, ProjectedAndCubeStages)
{
	FixedPixelKey key = modulateStage();
	key.stages[0].projected = true;
	key.stages[0].texture = TextureKind::Cube;
	std::string error;
	const auto translation = fixedPixelShader(key, error, glslang);
	ASSERT_TRUE(translation) << error;
	EXPECT_TRUE(contains(translation->text, "coordinate.xyz /= coordinate.w;"));
	EXPECT_TRUE(contains(translation->text, "uniform samplerCube smp0"));
	EXPECT_TRUE(contains(translation->text, "texture(smp0, coordinate.xyz)"));
	EXPECT_EQ(translation->shaderInterface.textures[0].kind, TextureKind::Cube);
}

TEST(RetailShaderFixedFunction, PassthroughCoordinatesFollowTheDeclaredSize)
{
	FixedVertexKey key = unlitTextured();
	const std::string plain = vertexText(key);
	EXPECT_TRUE(contains(plain, "t0 = in_texcoord0;\n\tt0.z = 0.0;\n\tt0.w = 0.0;\n\tout_l0 = t0;"));
	key.stages[0].transformCount = 2;
	const std::string transformed = vertexText(key);
	EXPECT_TRUE(contains(transformed, "t0 = in_texcoord0;\n\tt0.w = 0.0;\n\tt0.z = 1.0;"));
	EXPECT_TRUE(contains(transformed, "dot(t0, U.c[20])"));
	EXPECT_TRUE(contains(transformed, "t0.z = 0.0;\n\tt0.w = 0.0;"));
	key.stages[0].transformCount = 3;
	key.stages[0].projected = true;
	const std::string projected = vertexText(key);
	EXPECT_TRUE(contains(projected, "t0.w = t0.z;\n\tout_l0"));
}

TEST(RetailShaderFixedFunction, GeneratedCoordinates)
{
	FixedVertexKey key = unlitTextured();
	key.normal = true;
	const std::pair<TexcoordSource, std::string> cases[] = {
		{TexcoordSource::CameraNormal, "t0 = vec4(normal, 1.0);"},
		{TexcoordSource::CameraPosition, "t0 = vec4(eye.xyz, 1.0);"},
		{TexcoordSource::CameraReflection, "t0 = vec4(reflect(normalize(eye.xyz), normal), 1.0);"},
		{TexcoordSource::SphereMap, "t0 = vec4(r.xy / m + 0.5, 0.0, 1.0);"},
	};
	for (const auto &[source, expression] : cases)
	{
		key.stages[0].source = source;
		key.stages[0].transformCount = 0;
		const std::string text = vertexText(key);
		EXPECT_TRUE(contains(text, expression)) << static_cast<int>(source);
		if (source != TexcoordSource::SphereMap)
		{
			EXPECT_TRUE(contains(text, "t0.w = 0.0;\n\tout_l0")) << static_cast<int>(source);
		}
		key.stages[0].transformCount = 3;
		EXPECT_TRUE(contains(vertexText(key), "dot(t0, U.c[20])")) << static_cast<int>(source);
	}
}

TEST(RetailShaderFixedFunction, LightingSumsTheKeyedLights)
{
	FixedVertexKey key = unlitTextured();
	key.normal = true;
	key.lighting = true;
	key.lights = {LightKind::Directional, LightKind::Point, LightKind::None, LightKind::None};
	key.specularEnable = true;
	const std::string text = vertexText(key);
	EXPECT_TRUE(contains(text, "normalize(-U.c[53].xyz)"));
	EXPECT_TRUE(contains(text, "U.c[59].xyz - eye.xyz"));
	EXPECT_FALSE(contains(text, "U.c[66]"));
	EXPECT_TRUE(contains(text, "lit.w = in_diffuse.w;"));
	EXPECT_TRUE(contains(text, "pow(highlight, U.c[16].x)"));
	EXPECT_TRUE(contains(text, "U.c[13] * U.c[17]"));
	key.colorVertex = false;
	EXPECT_TRUE(contains(vertexText(key), "lit.w = U.c[12].w;"));
	key.normal = false;
	EXPECT_TRUE(contains(vertexText(key), "vec3 normal = vec3(0.0);"));
}

TEST(RetailShaderFixedFunction, ScreenPositionsSkipTransformsAndUseSpecularFog)
{
	FixedVertexKey key = unlitTextured();
	key.position = PositionKind::Screen;
	key.specular = true;
	key.stages[0].transformCount = 2;
	const std::string text = vertexText(key);
	EXPECT_TRUE(contains(text, "U.c[11]"));
	EXPECT_FALSE(contains(text, "dot(t0, U.c[20])"));
	EXPECT_TRUE(contains(text, "float fogFactor = specular.w;"));
	EXPECT_FALSE(contains(text, "int mode = int(U.fog.x);"));
}

TEST(RetailShaderFixedFunction, VertexFogUsesDepthOrRange)
{
	FixedVertexKey key = unlitTextured();
	EXPECT_TRUE(contains(vertexText(key), "float depth = abs(eye.z);"));
	key.rangeFog = true;
	EXPECT_TRUE(contains(vertexText(key), "float depth = length(eye.xyz);"));
}

TEST(RetailShaderFixedFunction, KeyHashesSeparateKeys)
{
	std::set<uint64_t> hashes;
	FixedVertexKey vertex = unlitTextured();
	hashes.insert(fixedKeyHash(vertex));
	vertex.stages[3].transformCount = 2;
	hashes.insert(fixedKeyHash(vertex));
	vertex.lights[1] = LightKind::Spot;
	hashes.insert(fixedKeyHash(vertex));
	FixedPixelKey pixel = modulateStage();
	hashes.insert(fixedKeyHash(pixel));
	pixel.stages[0].colorArguments[2] |= StageArgument::Complement;
	hashes.insert(fixedKeyHash(pixel));
	EXPECT_EQ(hashes.size(), 5u);
	EXPECT_EQ(fixedKeyHash(unlitTextured()), fixedKeyHash(unlitTextured()));
}

TEST(RetailShaderFixedFunction, TransposedMatricesFillFourRegisters)
{
	Constants constants{};
	const float matrix[4][4] = {{1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 15, 16}};
	setTransposed(constants, FixedRegister::worldView, matrix);
	EXPECT_EQ(constants.c[0][1], 5.0f);
	EXPECT_EQ(constants.c[3][0], 4.0f);
	EXPECT_EQ(constants.c[3][3], 16.0f);
}

TEST(RetailShaderFixedFunction, ClipVariantWritesClipDistancesFromTheProjectedPosition)
{
	FixedVertexKey key = unlitTextured();
	EXPECT_FALSE(contains(vertexText(key), "gl_ClipDistance"));
	key.clipPlanes = true;
	const std::string text = vertexText(key);
	EXPECT_TRUE(contains(text, "vec4 bumpLuminance[8]; vec4 clipPlanes[6]; } U;"));
	EXPECT_TRUE(contains(text, "out float gl_ClipDistance[6];"));
	EXPECT_TRUE(contains(text, "\tgl_ClipDistance[3] = dot(U.clipPlanes[3], gl_Position);\n"));
	EXPECT_NE(fixedKeyHash(key), fixedKeyHash(unlitTextured()));
}
