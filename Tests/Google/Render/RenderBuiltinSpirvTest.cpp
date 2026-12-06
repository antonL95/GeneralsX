#include "RetailShader/Spirv.h"
#include "W3DDevice/GameClient/LayerBuiltinSpirv.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

namespace
{

struct BuiltinShaderCase
{
	const char *file;
	bool pixel;
	std::span<const std::uint32_t> expected;
};

TEST(RenderBuiltinSpirv, CheckedInHeaderMatchesGlslSources)
{
	const std::filesystem::path dir(GENERALSX_BUILTIN_SHADER_DIR);
	const BuiltinShaderCase cases[] = {
		{"LayerUiBatch.vert", false, RetailFX::BuiltinSpirv::LayerUiBatchVert},
		{"LayerUiBatchTextured.frag", true, RetailFX::BuiltinSpirv::LayerUiBatchTexturedFrag},
		{"LayerUiBatchDiffuse.frag", true, RetailFX::BuiltinSpirv::LayerUiBatchDiffuseFrag},
		{"LayerUiBatchGrayscale.frag", true, RetailFX::BuiltinSpirv::LayerUiBatchGrayscaleFrag},
		{"LayerCursor.vert", false, RetailFX::BuiltinSpirv::LayerCursorVert},
		{"LayerCursor.frag", true, RetailFX::BuiltinSpirv::LayerCursorFrag},
		{"SmudgeBackdrop.vert", false, RetailFX::BuiltinSpirv::SmudgeBackdropVert},
		{"SmudgeBackdrop.frag", true, RetailFX::BuiltinSpirv::SmudgeBackdropFrag},
		{"WaterReflectionCopy.vert", false, RetailFX::BuiltinSpirv::WaterReflectionCopyVert},
		{"WaterReflectionCopy.frag", true, RetailFX::BuiltinSpirv::WaterReflectionCopyFrag},
		{"WaterReflectionOverlay.vert", false, RetailFX::BuiltinSpirv::WaterReflectionOverlayVert},
		{"WaterReflectionOverlay.frag", true, RetailFX::BuiltinSpirv::WaterReflectionOverlayFrag},
	};
	for (const auto &entry : cases)
	{
		std::ifstream reader(dir / entry.file, std::ios::binary);
		ASSERT_TRUE(reader) << entry.file;
		const std::string source((std::istreambuf_iterator<char>(reader)), std::istreambuf_iterator<char>());
		std::string error;
		const auto compiled = RetailShader::spirvFromGlsl(source, entry.pixel, error);
		ASSERT_TRUE(compiled) << entry.file << ": " << error;
		const std::vector<std::uint32_t> expected(entry.expected.begin(), entry.expected.end());
		EXPECT_EQ(*compiled, expected) << entry.file;
	}
}

}
