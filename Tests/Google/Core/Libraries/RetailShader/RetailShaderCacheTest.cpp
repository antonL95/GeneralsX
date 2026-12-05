#include "RetailShader/Cache.h"

#include <gtest/gtest.h>

#include <filesystem>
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

Options projectedFirstStage()
{
	Options options;
	options.projectedTextures = 1;
	return options;
}

}

TEST(RetailShaderCacheTest, KeyDependsOnBytecodeAndOptions)
{
	const auto program = pixelProgram(2);
	const auto key = cacheKey(program, Options{});
	EXPECT_EQ(key, cacheKey(pixelProgram(2), Options{}));
	EXPECT_NE(key, cacheKey(pixelProgram(3), Options{}));
	EXPECT_NE(key, cacheKey(program, projectedFirstStage()));
	Options cube;
	cube.textureKinds[1] = TextureKind::Cube;
	EXPECT_NE(key, cacheKey(program, cube));
	Options clip;
	clip.clipPlanes = true;
	EXPECT_NE(key, cacheKey(program, clip));
	Options glslangWriter;
	glslangWriter.spirvWriter = SpirvWriter::Glslang;
	EXPECT_NE(key, cacheKey(program, glslangWriter));
	clip.spirvWriter = SpirvWriter::Glslang;
	EXPECT_NE(cacheKey(program, clip), cacheKey(program, glslangWriter));
	EXPECT_NE(cacheKey(program, clip), key);
}

TEST(RetailShaderCacheTest, TranslatesOncePerKey)
{
	TranslationCache cache;
	std::string error;
	const auto *first = cache.translateCached(pixelProgram(2), Options{}, error);
	ASSERT_NE(first, nullptr) << error;
	const auto *second = cache.translateCached(pixelProgram(2), Options{}, error);
	EXPECT_EQ(first, second);
	EXPECT_EQ(cache.size(), 1u);
	ASSERT_NE(cache.translateCached(pixelProgram(2), projectedFirstStage(), error), nullptr) << error;
	EXPECT_EQ(cache.size(), 2u);
}

TEST(RetailShaderCacheTest, FailedTranslationIsNotStored)
{
	TranslationCache cache;
	std::string error;
	const std::vector<uint32_t> broken{0xffff0200, 0x03000042};
	EXPECT_EQ(cache.translateCached(broken, Options{}, error), nullptr);
	EXPECT_FALSE(error.empty());
	EXPECT_EQ(cache.size(), 0u);
}

TEST(RetailShaderCacheTest, SerializedCacheRoundTrips)
{
	TranslationCache cache;
	std::string error;
	const auto *entry = cache.translateCached(pixelProgram(3), projectedFirstStage(), error);
	ASSERT_NE(entry, nullptr) << error;
	cache.insert(cacheKey(pixelProgram(3), projectedFirstStage()), CacheEntry{entry->translation, {1, 2, 3}});
	const auto bytes = cache.serialize();

	TranslationCache loaded;
	ASSERT_TRUE(loaded.deserialize(bytes, error)) << error;
	ASSERT_EQ(loaded.size(), 1u);
	const auto *restored = loaded.find(cacheKey(pixelProgram(3), projectedFirstStage()));
	ASSERT_NE(restored, nullptr);
	EXPECT_EQ(restored->translation.text, entry->translation.text);
	EXPECT_EQ(restored->translation.entry, entry->translation.entry);
	ASSERT_EQ(restored->translation.shaderInterface.textures.size(), 1u);
	EXPECT_EQ(restored->translation.shaderInterface.textures[0].kind, TextureKind::Cube);
	EXPECT_EQ(restored->binary, (std::vector<uint8_t>{1, 2, 3}));
	EXPECT_EQ(loaded.serialize(), bytes);
}

TEST(RetailShaderCacheTest, RejectsStaleOrDamagedCaches)
{
	TranslationCache cache;
	std::string error;
	ASSERT_NE(cache.translateCached(pixelProgram(2), Options{}, error), nullptr) << error;
	const auto bytes = cache.serialize();

	auto stale = bytes;
	stale[8] ^= 0xff;
	TranslationCache target;
	ASSERT_NE(target.translateCached(pixelProgram(2), projectedFirstStage(), error), nullptr) << error;
	EXPECT_FALSE(target.deserialize(stale, error));
	EXPECT_EQ(target.size(), 1u);

	for (size_t cut = 0; cut < bytes.size(); cut += 7)
	{
		const std::vector<uint8_t> truncated(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(cut));
		EXPECT_FALSE(target.deserialize(truncated, error)) << cut;
	}
	auto trailing = bytes;
	trailing.push_back(0);
	EXPECT_FALSE(target.deserialize(trailing, error));
	EXPECT_EQ(target.size(), 1u);
}

TEST(RetailShaderCacheTest, SpirvAndCustomTranslatorsPersistThroughAFile)
{
	TranslationCache cache;
	std::string error;
	unsigned calls = 0;
	const TranslateFunction withSpirv = [&](std::span<const uint32_t> tokens, const Options &options, std::string &failure) {
		++calls;
		auto translation = translate(tokens, options, failure);
		if (translation)
			translation->spirv = {0x07230203u, 0x00010000u, 42u};
		return translation;
	};
	ASSERT_NE(cache.translateCached(pixelProgram(2), Options{}, withSpirv, error), nullptr) << error;
	ASSERT_NE(cache.translateCached(pixelProgram(2), Options{}, withSpirv, error), nullptr) << error;
	EXPECT_EQ(calls, 1u);

	const auto folder = std::filesystem::temp_directory_path() / "retail_shader_cache_test";
	std::filesystem::create_directories(folder);
	const auto path = folder / "shaders.cache";
	ASSERT_EQ(cache.save(path, error), SaveResult::saved) << error;
	EXPECT_FALSE(std::filesystem::exists(path.string() + ".tmp"));

	TranslationCache loaded;
	ASSERT_TRUE(loaded.load(path, error)) << error;
	const auto *entry = loaded.find(cacheKey(pixelProgram(2), Options{}));
	ASSERT_NE(entry, nullptr);
	EXPECT_EQ(entry->translation.spirv, (std::vector<uint32_t>{0x07230203u, 0x00010000u, 42u}));

	EXPECT_FALSE(loaded.load(folder / "missing.cache", error));
	EXPECT_EQ(loaded.size(), 1u);
	std::filesystem::remove_all(folder);
}
