#include "RetailShader/Cache.h"

#include <gtest/gtest.h>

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

Options glsl()
{
	Options options;
	options.language = Language::Glsl;
	return options;
}

}

TEST(RetailShaderCacheTest, KeyDependsOnBytecodeAndOptions)
{
	const auto program = pixelProgram(2);
	const auto key = cacheKey(program, Options{});
	EXPECT_EQ(key, cacheKey(pixelProgram(2), Options{}));
	EXPECT_NE(key, cacheKey(pixelProgram(3), Options{}));
	EXPECT_NE(key, cacheKey(program, glsl()));
	Options projected;
	projected.projectedTextures = 1;
	EXPECT_NE(key, cacheKey(program, projected));
	Options cube;
	cube.textureKinds[1] = TextureKind::Cube;
	EXPECT_NE(key, cacheKey(program, cube));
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
	ASSERT_NE(cache.translateCached(pixelProgram(2), glsl(), error), nullptr) << error;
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
	const auto *entry = cache.translateCached(pixelProgram(3), glsl(), error);
	ASSERT_NE(entry, nullptr) << error;
	cache.insert(cacheKey(pixelProgram(3), glsl()), CacheEntry{entry->translation, {1, 2, 3}});
	const auto bytes = cache.serialize();

	TranslationCache loaded;
	ASSERT_TRUE(loaded.deserialize(bytes, error)) << error;
	ASSERT_EQ(loaded.size(), 1u);
	const auto *restored = loaded.find(cacheKey(pixelProgram(3), glsl()));
	ASSERT_NE(restored, nullptr);
	EXPECT_EQ(restored->translation.text, entry->translation.text);
	EXPECT_EQ(restored->translation.entry, entry->translation.entry);
	ASSERT_EQ(restored->translation.interface.textures.size(), 1u);
	EXPECT_EQ(restored->translation.interface.textures[0].kind, TextureKind::Cube);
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
	ASSERT_NE(target.translateCached(pixelProgram(2), glsl(), error), nullptr) << error;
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
