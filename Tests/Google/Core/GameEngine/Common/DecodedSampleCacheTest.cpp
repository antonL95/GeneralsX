#include "Common/DecodedSampleCache.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace
{
struct FakePcm
{
	std::vector<std::uint8_t> bytes;
};

using Cache = DecodedSampleCache<FakePcm>;

int g_decodes = 0;

std::shared_ptr<const FakePcm> Play(Cache &cache, const std::string &file, std::size_t size)
{
	if (auto hit = cache.find(file))
		return hit;
	++g_decodes;
	auto pcm = std::make_shared<FakePcm>();
	pcm->bytes.assign(size, 1);
	cache.insert(file, pcm);
	return pcm;
}
}

TEST(DecodedSampleCacheTest, SecondPlayDoesNotDecode)
{
	g_decodes = 0;
	Cache cache;
	Play(cache, "a.wav", 100);
	Play(cache, "a.wav", 100);
	EXPECT_EQ(g_decodes, 1);
	EXPECT_EQ(cache.bytes(), 100u);
}

TEST(DecodedSampleCacheTest, RefusesPastCap)
{
	Cache cache;
	auto big = std::make_shared<FakePcm>();
	big->bytes.resize(Cache::CAP_BYTES - 10);
	EXPECT_TRUE(cache.insert("big", big));
	auto more = std::make_shared<FakePcm>();
	more->bytes.resize(11);
	EXPECT_FALSE(cache.insert("more", more));
	EXPECT_EQ(cache.find("more"), nullptr);
}

TEST(DecodedSampleCacheTest, ClearForgetsEverything)
{
	Cache cache;
	Play(cache, "x", 5);
	cache.clear();
	EXPECT_EQ(cache.find("x"), nullptr);
	EXPECT_EQ(cache.bytes(), 0u);
}

TEST(DecodedSampleCacheTest, LoopedAndOneShotShareOneDecode)
{
	Cache cache;
	int decodes = 0;
	const auto decode = [&](FakePcm &pcm)
	{
		++decodes;
		pcm.bytes.assign(64, 2);
		return true;
	};
	const auto firstLoop = decodeThroughCache(cache, "loop.wav", true, decode);
	const auto secondLoop = decodeThroughCache(cache, "loop.wav", true, decode);
	const auto oneShot = decodeThroughCache(cache, "loop.wav", true, decode);
	EXPECT_EQ(decodes, 1);
	EXPECT_EQ(firstLoop, secondLoop);
	EXPECT_EQ(firstLoop, oneShot);
}

TEST(DecodedSampleCacheTest, UncacheableDecodesEveryTime)
{
	Cache cache;
	int decodes = 0;
	const auto decode = [&](FakePcm &pcm)
	{
		++decodes;
		pcm.bytes.assign(8, 1);
		return true;
	};
	decodeThroughCache(cache, "s.wav", false, decode);
	decodeThroughCache(cache, "s.wav", false, decode);
	EXPECT_EQ(decodes, 2);
	EXPECT_EQ(cache.bytes(), 0u);
}

TEST(DecodedSampleCacheTest, FailedDecodeIsNotCached)
{
	Cache cache;
	int decodes = 0;
	const auto fail = [&](FakePcm &)
	{
		++decodes;
		return false;
	};
	EXPECT_EQ(decodeThroughCache(cache, "bad.wav", true, fail), nullptr);
	EXPECT_EQ(decodeThroughCache(cache, "bad.wav", true, fail), nullptr);
	EXPECT_EQ(decodes, 2);
}
