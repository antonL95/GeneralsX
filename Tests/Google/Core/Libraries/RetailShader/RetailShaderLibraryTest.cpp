#include "RetailShader/ShaderLibrary.h"

#ifdef RETAIL_SHADER_HAS_SPIRV
#include "RetailShader/Spirv.h"
#endif

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <vector>

namespace
{

using namespace RetailShader;

std::vector<uint32_t> pixelProgram(uint32_t samplerType)
{
	return {
		0xffff0200,
		0x0200001f, 0x80000000, 0xb00f0000,
		0x0200001f, 0x80000000 | (samplerType << 27), 0xa00f0800,
		0x03000042, 0x800f0000, 0xb0e40000, 0xa0e40800,
		0x02000001, 0x800f0800, 0x80e40000,
		0x0000ffff,
	};
}

void identity(float (&m)[4][4])
{
	for (unsigned row = 0; row < 4; ++row)
		for (unsigned column = 0; column < 4; ++column)
			m[row][column] = row == column ? 1.0f : 0.0f;
}

FixedDrawState litState()
{
	FixedDrawState state;
	uint32_t stride = 0;
	std::string error;
	state.elements = *fvfElements(0x002 | 0x010 | 0x100, stride, error);
	identity(state.world);
	identity(state.view);
	identity(state.projection);
	for (auto &matrix : state.texture)
		identity(matrix);
	for (uint32_t stage = 0; stage < fixedStageCount; ++stage)
	{
		state.stage[stage][1] = stage == 0 ? 4 : 1;
		state.stage[stage][2] = 2;
		state.stage[stage][3] = 0;
		state.stage[stage][4] = stage == 0 ? 2 : 1;
		state.stage[stage][5] = 2;
		state.stage[stage][11] = stage;
	}
	state.render[141] = 1;
	return state;
}

struct Counters
{
	unsigned translated = 0;
	unsigned finished = 0;
};

TranslateFunction countingTranslate(Counters &counters, bool succeed = true)
{
	return [&counters, succeed](std::span<const uint32_t> tokens, const Options &options,
			   std::string &error) -> std::optional<Translation> {
		++counters.translated;
		if (!succeed)
		{
			error = "stub refuses";
			return std::nullopt;
		}
		auto translation = translate(tokens, options, error);
		if (translation)
			translation->spirv = {0x07230203u, static_cast<uint32_t>(tokens.size())};
		return translation;
	};
}

FinishFunction countingFinish(Counters &counters)
{
	return [&counters](Translation &translation, bool pixel, std::string &) {
		++counters.finished;
		translation.spirv = {0x07230203u, pixel ? 1u : 0u};
		return true;
	};
}

std::filesystem::path cachePath(const char *name)
{
	return std::filesystem::temp_directory_path() / name;
}

}

TEST(RetailShaderLibraryTest, TranslatesEachShaderOnce)
{
	Counters counters;
	ShaderLibrary library({}, countingTranslate(counters), countingFinish(counters));
	std::string error;
	const auto *first = library.shaderFor(pixelProgram(2), Options{}, error);
	ASSERT_NE(first, nullptr) << error;
	EXPECT_EQ(library.shaderFor(pixelProgram(2), Options{}, error), first);
	EXPECT_EQ(counters.translated, 1u);
	EXPECT_EQ(library.stats().built, 1u);
	EXPECT_EQ(library.stats().hits, 1u);
	Options cube;
	cube.textureKinds[0] = TextureKind::Cube;
	EXPECT_NE(library.shaderFor(pixelProgram(2), cube, error), first);
	EXPECT_EQ(counters.translated, 2u);
}

TEST(RetailShaderLibraryTest, RemembersFailuresWithTheirError)
{
	Counters counters;
	ShaderLibrary library({}, countingTranslate(counters, false), countingFinish(counters));
	std::string error;
	EXPECT_EQ(library.shaderFor(pixelProgram(2), Options{}, error), nullptr);
	EXPECT_EQ(error, "stub refuses");
	error.clear();
	EXPECT_EQ(library.shaderFor(pixelProgram(2), Options{}, error), nullptr);
	EXPECT_EQ(error, "stub refuses");
	EXPECT_EQ(counters.translated, 2u);
	EXPECT_EQ(library.stats().failures, 1u);
	EXPECT_EQ(library.stats().fallbacks, 0u);
}

TEST(RetailShaderLibraryTest, FallsBackToGlslangOnceWhenTheOwnWriterRefuses)
{
	std::vector<SpirvWriter> asked;
	ShaderLibrary library({},
		[&asked](std::span<const uint32_t>, const Options &options, std::string &error) -> std::optional<Translation> {
			asked.push_back(options.spirvWriter);
			if (options.spirvWriter == SpirvWriter::Own)
			{
				error = "own SPIR-V writer: forced refusal";
				return std::nullopt;
			}
			Translation translation;
			translation.spirv = {0x07230203u, 0x6c736c67u};
			return translation;
		},
		[](Translation &, bool, std::string &) { return true; });
	std::vector<std::string> reports;
	library.setReport([&reports](const std::string &message) { reports.push_back(message); });
	std::string error;
	const auto *first = library.shaderFor(pixelProgram(2), Options{}, error);
	ASSERT_NE(first, nullptr) << error;
	EXPECT_EQ(library.shaderFor(pixelProgram(2), Options{}, error), first);
	EXPECT_EQ(first->translation.spirv, (std::vector<uint32_t>{0x07230203u, 0x6c736c67u}));
	EXPECT_EQ(asked, (std::vector<SpirvWriter>{SpirvWriter::Own, SpirvWriter::Glslang}));
	ASSERT_EQ(reports.size(), 1u);
	EXPECT_NE(reports[0].find("own SPIR-V writer refused shader "), std::string::npos) << reports[0];
	EXPECT_NE(reports[0].find("forced refusal, glslang used"), std::string::npos) << reports[0];
	EXPECT_EQ(library.stats().fallbacks, 1u);
	EXPECT_EQ(library.stats().failures, 0u);
}

TEST(RetailShaderLibraryTest, GlslangOverrideBuildsOnlyWithGlslang)
{
	EXPECT_EQ(spirvWriterNamed("glslang"), SpirvWriter::Glslang);
	EXPECT_EQ(spirvWriterNamed("own"), SpirvWriter::Own);
	EXPECT_FALSE(spirvWriterNamed("Glslang"));
	std::vector<SpirvWriter> asked;
	ShaderLibrary library({},
		[&asked](std::span<const uint32_t> tokens, const Options &options, std::string &error) {
			asked.push_back(options.spirvWriter);
			return translate(tokens, options, error);
		},
		[](Translation &, bool, std::string &) { return true; });
	EXPECT_EQ(library.writer(), SpirvWriter::Own);
	library.setWriter(*spirvWriterNamed("glslang"));
	std::string error;
	const auto *entry = library.shaderFor(pixelProgram(2), Options{}, error);
	ASSERT_NE(entry, nullptr) << error;
	EXPECT_EQ(asked, (std::vector<SpirvWriter>{SpirvWriter::Glslang}));
	std::string glslangError;
	const auto glslang = translate(pixelProgram(2), Options{.spirvWriter = SpirvWriter::Glslang}, glslangError);
	ASSERT_TRUE(glslang) << glslangError;
	EXPECT_EQ(entry->translation.text, glslang->text);
	EXPECT_EQ(entry->translation.spirv, glslang->spirv);
	EXPECT_EQ(library.stats().fallbacks, 0u);
}

TEST(RetailShaderLibraryTest, FixedFunctionFormsTheOwnWriterRefusesFallBackToGlslang)
{
	Counters counters;
	ShaderLibrary library({}, countingTranslate(counters), countingFinish(counters));
	std::vector<std::string> reports;
	library.setReport([&reports](const std::string &message) { reports.push_back(message); });
	FixedDrawState state = litState();
	state.points = true;
	std::string error;
	const auto program = library.fixedFor(state, false, error);
	ASSERT_TRUE(program) << error;
	ASSERT_EQ(reports.size(), 1u);
	EXPECT_NE(reports[0].find("own SPIR-V writer refused fixed vertex key "), std::string::npos) << reports[0];
	EXPECT_EQ(library.stats().fallbacks, 1u);
	ASSERT_TRUE(library.fixedFor(state, false, error)) << error;
	EXPECT_EQ(reports.size(), 1u);
	EXPECT_EQ(library.stats().fallbacks, 1u);
}

TEST(RetailShaderLibraryTest, BuildsFixedProgramsOncePerKey)
{
	Counters counters;
	ShaderLibrary library({}, countingTranslate(counters), countingFinish(counters));
	std::string error;
	const auto program = library.fixedFor(litState(), false, error);
	ASSERT_TRUE(program) << error;
	ASSERT_NE(program->vertex, nullptr);
	ASSERT_NE(program->pixel, nullptr);
	EXPECT_EQ(program->pixel->translation.spirv.back(), 1u);
	EXPECT_EQ(counters.finished, 2u);
	const auto again = library.fixedFor(litState(), false, error);
	ASSERT_TRUE(again) << error;
	EXPECT_EQ(again->vertex, program->vertex);
	EXPECT_EQ(again->pixel, program->pixel);
	EXPECT_EQ(counters.finished, 2u);
	const auto withShader = library.fixedFor(litState(), true, error);
	ASSERT_TRUE(withShader) << error;
	EXPECT_EQ(withShader->pixel, nullptr);
	EXPECT_EQ(counters.translated, 0u);
}

TEST(RetailShaderLibraryTest, FixedPixelConstantsKeepABoundShadersRegisters)
{
	auto state = litState();
	state.render[15] = 1;
	state.render[24] = 96;
	state.render[25] = 7;
	Constants vertex{};
	Constants pixel{};
	pixel.c[3][0] = 0.5f;
	ShaderLibrary::fixedConstants(state, true, vertex, pixel);
	EXPECT_EQ(pixel.c[3][0], 0.5f);
	Constants fixedOnly{};
	ShaderLibrary::fixedConstants(state, false, vertex, fixedOnly);
	EXPECT_EQ(pixel.fixed.alphaTest[0], fixedOnly.fixed.alphaTest[0]);
	EXPECT_EQ(pixel.fixed.alphaTest[1], fixedOnly.fixed.alphaTest[1]);
}

TEST(RetailShaderLibraryTest, KeepsTranslationsAcrossRunsInTheCacheFile)
{
	const auto path = cachePath("retail-shader-library-test.cache");
	std::filesystem::remove(path);
	std::string error;
	{
		Counters counters;
		ShaderLibrary library(path, countingTranslate(counters), countingFinish(counters));
		ASSERT_NE(library.shaderFor(pixelProgram(2), Options{}, error), nullptr) << error;
		ASSERT_TRUE(library.fixedFor(litState(), false, error)) << error;
		ASSERT_TRUE(library.save(error)) << error;
	}
	Counters counters;
	ShaderLibrary library(path, countingTranslate(counters), countingFinish(counters));
	EXPECT_EQ(library.stats().loaded, 3u);
	EXPECT_TRUE(library.stats().loadError.empty());
	ASSERT_NE(library.shaderFor(pixelProgram(2), Options{}, error), nullptr) << error;
	ASSERT_TRUE(library.fixedFor(litState(), false, error)) << error;
	EXPECT_EQ(counters.translated, 0u);
	EXPECT_EQ(counters.finished, 0u);
	std::filesystem::remove(path);
}

TEST(RetailShaderLibraryTest, StartsEmptyOnABrokenCacheFile)
{
	const auto path = cachePath("retail-shader-library-broken.cache");
	{
		std::ofstream(path, std::ios::binary) << "not a cache";
	}
	Counters counters;
	ShaderLibrary library(path, countingTranslate(counters), countingFinish(counters));
	EXPECT_EQ(library.stats().loaded, 0u);
	EXPECT_FALSE(library.stats().loadError.empty());
	std::string error;
	ASSERT_NE(library.shaderFor(pixelProgram(2), Options{}, error), nullptr) << error;
	ASSERT_TRUE(library.save(error)) << error;
	ShaderLibrary reloaded(path, countingTranslate(counters), countingFinish(counters));
	EXPECT_EQ(reloaded.stats().loaded, 1u);
	std::filesystem::remove(path);
}

TEST(RetailShaderLibraryTest, DropsTheCacheFileOnceItPassesTheLimit)
{
	const auto path = cachePath("retail-shader-library-limit.cache");
	std::filesystem::remove(path);
	std::string error;
	{
		Counters counters;
		ShaderLibrary library(path, countingTranslate(counters), countingFinish(counters));
		ASSERT_NE(library.shaderFor(pixelProgram(2), Options{}, error), nullptr) << error;
		ASSERT_TRUE(library.save(error)) << error;
	}
	const auto size = std::filesystem::file_size(path);
	Counters counters;
	ShaderLibrary library(path, countingTranslate(counters), countingFinish(counters), size + 16);
	EXPECT_EQ(library.stats().loaded, 1u);
	const auto *kept = library.shaderFor(pixelProgram(2), Options{}, error);
	ASSERT_NE(kept, nullptr) << error;
	ASSERT_NE(library.shaderFor(pixelProgram(3), Options{}, error), nullptr) << error;
	EXPECT_FALSE(library.save(error));
	EXPECT_NE(error.find("dropped"), std::string::npos);
	EXPECT_FALSE(std::filesystem::exists(path));
	EXPECT_EQ(library.stats().dropped, 1u);
	EXPECT_EQ(library.shaderFor(pixelProgram(2), Options{}, error), kept);
	ASSERT_NE(library.shaderFor(pixelProgram(4), Options{}, error), nullptr) << error;
	EXPECT_TRUE(library.save(error)) << error;
	EXPECT_TRUE(error.empty());
	EXPECT_EQ(library.stats().dropped, 2u);
	EXPECT_FALSE(std::filesystem::exists(path));
}

TEST(RetailShaderLibraryTest, RemovesACacheFileOverTheLimitAtLoad)
{
	const auto path = cachePath("retail-shader-library-oversized.cache");
	std::filesystem::remove(path);
	std::string error;
	{
		Counters counters;
		ShaderLibrary library(path, countingTranslate(counters), countingFinish(counters));
		ASSERT_NE(library.shaderFor(pixelProgram(2), Options{}, error), nullptr) << error;
		ASSERT_TRUE(library.save(error)) << error;
	}
	Counters counters;
	ShaderLibrary library(path, countingTranslate(counters), countingFinish(counters), 8);
	EXPECT_EQ(library.stats().loaded, 0u);
	EXPECT_FALSE(library.stats().loadError.empty());
	EXPECT_FALSE(std::filesystem::exists(path));
}

TEST(RetailShaderLibraryTest, RemovesCachesOfOtherTranslatorVersions)
{
	const auto folder = cachePath("retail-shader-library-stale");
	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);
	const auto touch = [&](const std::string &name) { std::ofstream(folder / name, std::ios::binary) << "x"; };
	touch(cacheFileName());
	touch("retail-shader-v1.cache");
	touch("retail-shader-v2.cache.tmp");
	touch("retail-shader-notes.txt");
	touch("other.cache");
	EXPECT_EQ(cacheFileName(), "retail-shader-v" + std::to_string(translatorVersion) + ".cache");
	EXPECT_EQ(removeStaleCaches(folder), 2u);
	EXPECT_TRUE(std::filesystem::exists(folder / cacheFileName()));
	EXPECT_FALSE(std::filesystem::exists(folder / "retail-shader-v1.cache"));
	EXPECT_FALSE(std::filesystem::exists(folder / "retail-shader-v2.cache.tmp"));
	EXPECT_TRUE(std::filesystem::exists(folder / "retail-shader-notes.txt"));
	EXPECT_TRUE(std::filesystem::exists(folder / "other.cache"));
	EXPECT_EQ(removeStaleCaches(folder / "missing"), 0u);
	std::filesystem::remove_all(folder);
}

TEST(RetailShaderLibraryTest, OpensInItsFolderAndClearsOtherVersions)
{
	const auto folder = cachePath("retail-shader-library-open") / "ShaderCache";
	std::filesystem::remove_all(folder.parent_path());
	std::string error;
	{
		Counters counters;
		auto opened = openShaderLibrary(folder, countingTranslate(counters), countingFinish(counters));
		ASSERT_TRUE(opened.library);
		EXPECT_TRUE(opened.folderReady);
		EXPECT_EQ(opened.staleRemoved, 0u);
		EXPECT_TRUE(std::filesystem::is_directory(folder));
		ASSERT_NE(opened.library->shaderFor(pixelProgram(2), Options{}, error), nullptr) << error;
		ASSERT_TRUE(opened.library->save(error)) << error;
	}
	EXPECT_TRUE(std::filesystem::exists(folder / cacheFileName()));
	std::ofstream(folder / "retail-shader-v1.cache", std::ios::binary) << "x";
	Counters counters;
	auto opened = openShaderLibrary(folder, countingTranslate(counters), countingFinish(counters));
	EXPECT_EQ(opened.staleRemoved, 1u);
	EXPECT_EQ(opened.library->stats().loaded, 1u);
	ASSERT_NE(opened.library->shaderFor(pixelProgram(2), Options{}, error), nullptr) << error;
	EXPECT_EQ(counters.translated, 0u);
	std::filesystem::remove_all(folder.parent_path());
}

TEST(RetailShaderLibraryTest, WorksInMemoryWhenTheFolderCannotBeMade)
{
	const auto blocker = cachePath("retail-shader-library-blocker");
	std::filesystem::remove_all(blocker);
	std::ofstream(blocker, std::ios::binary) << "x";
	Counters counters;
	auto opened = openShaderLibrary(blocker / "ShaderCache", countingTranslate(counters), countingFinish(counters));
	ASSERT_TRUE(opened.library);
	EXPECT_FALSE(opened.folderReady);
	std::string error;
	ASSERT_NE(opened.library->shaderFor(pixelProgram(2), Options{}, error), nullptr) << error;
	EXPECT_TRUE(opened.library->save(error)) << error;
	EXPECT_FALSE(std::filesystem::exists(blocker / "ShaderCache"));
	std::filesystem::remove(blocker);
}

#ifdef RETAIL_SHADER_HAS_SPIRV
TEST(RetailShaderLibraryTest, FinishesGlslOnlyTranslationsWithSpirv)
{
	Translation translation;
	translation.text = "#version 450\nlayout(location = 0) out vec4 target;\nvoid main() { target = vec4(1.0); }\n";
	std::string error;
	ASSERT_TRUE(finishWithSpirv(translation, true, error)) << error;
	ASSERT_GT(translation.spirv.size(), 5u);
	EXPECT_EQ(translation.spirv[0], 0x07230203u);
	const std::vector<uint32_t> kept = {0x07230203u, 7u};
	translation.spirv = kept;
	EXPECT_TRUE(finishWithSpirv(translation, true, error));
	EXPECT_EQ(translation.spirv, kept);
	Translation broken;
	broken.text = "#version 450\nvoid main() { undefined_name = 1; }\n";
	EXPECT_FALSE(finishWithSpirv(broken, true, error));
	EXPECT_FALSE(error.empty());
	EXPECT_TRUE(broken.spirv.empty());
}
#endif
