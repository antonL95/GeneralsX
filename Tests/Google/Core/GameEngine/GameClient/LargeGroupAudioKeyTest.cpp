#include "GameClient/LargeGroupAudioKey.h"

#include <gtest/gtest.h>

#include <cctype>
#include <random>
#include <string>
#include <vector>

namespace
{

struct CaseInsensitive
{
	bool operator()(const std::string& a, const std::string& b) const
	{
		if (a.size() != b.size())
			return false;
		for (std::size_t i = 0; i < a.size(); ++i)
		{
			if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
				return false;
		}
		return true;
	}
};

std::int32_t scanLikeTally(const std::vector<std::string>& keys, const std::vector<std::string>& patterns)
{
	const CaseInsensitive equal;
	for (std::size_t k = 0; k < keys.size(); ++k)
	{
		bool any = false;
		for (const std::string& pattern : patterns)
			any = any || equal(keys[k], pattern);
		if (any)
			return static_cast<std::int32_t>(k);
	}
	return -1;
}

std::string mixCase(std::string text, std::mt19937& rng)
{
	for (char& c : text)
		c = (rng() & 1) ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return text;
}

}

TEST(LargeGroupAudioKey, MemoEqualsCaseInsensitiveMatch)
{
	const std::vector<std::string> vocabulary = {"Infantry", "Cavalry", "Orc", "Elf", "Dwarf", "Troll", "Horse", "Pikeman",
		"Archer", "Siege", "Uruk", "Mumakil", "Ent", "Eagle"};
	std::mt19937 rng(4242u);
	auto randomSet = [&](std::size_t maxSize) {
		std::vector<std::string> set;
		const std::size_t n = rng() % (maxSize + 1);
		for (std::size_t i = 0; i < n; ++i)
			set.push_back(mixCase(vocabulary[rng() % vocabulary.size()], rng));
		return set;
	};

	std::vector<std::vector<std::string>> sounds;
	for (int s = 0; s < 40; ++s)
		sounds.push_back(randomSet(4));
	std::vector<const std::vector<std::string>*> patterns;
	for (const auto& sound : sounds)
		patterns.push_back(&sound);

	std::vector<std::vector<std::string>> owners;
	for (int o = 0; o < 200; ++o)
		owners.push_back(randomSet(5));

	LargeGroupAudioKeyMemo<std::string, CaseInsensitive> memo;
	memo.reset(patterns);
	int matched = 0;
	for (int pass = 0; pass < 3; ++pass)
	{
		for (std::size_t o = 0; o < owners.size(); ++o)
		{
			const std::int32_t* row = memo.row(&owners[o], owners[o]);
			for (std::size_t s = 0; s < sounds.size(); ++s)
			{
				const std::int32_t expected = scanLikeTally(owners[o], sounds[s]);
				ASSERT_EQ(row[s], expected) << "owner " << o << " sound " << s;
				matched += expected >= 0;
			}
		}
	}
	EXPECT_GT(matched, 100);
}

TEST(LargeGroupAudioKey, FirstOwnerKeyWinsNotFirstPattern)
{
	const std::vector<std::string> keys = {"cavalry", "INFANTRY"};
	const std::vector<std::string> patterns = {"Infantry", "Cavalry"};
	EXPECT_EQ(matchedKeyIndex(keys, patterns, CaseInsensitive{}), 0);
	EXPECT_EQ(matchedKeyIndex(std::vector<std::string>{"orc"}, patterns, CaseInsensitive{}), -1);
	EXPECT_EQ(matchedKeyIndex(std::vector<std::string>{}, patterns, CaseInsensitive{}), -1);
}

TEST(LargeGroupAudioKey, ResetDropsRows)
{
	const std::vector<std::string> keys = {"Orc"};
	const std::vector<std::string> first = {"orc"};
	const std::vector<std::string> second = {"elf"};
	LargeGroupAudioKeyMemo<std::string, CaseInsensitive> memo;
	memo.reset({&first});
	EXPECT_EQ(memo.row(&keys, keys)[0], 0);
	memo.reset({&second});
	EXPECT_EQ(memo.row(&keys, keys)[0], -1);
	memo.clear();
	EXPECT_FALSE(memo.ready());
}

TEST(LargeGroupAudioKey, AnyKeyMatchedLooksOnlyInsideTheMapColumns)
{
	const std::int32_t row[] = {-1, -1, 2, -1, 0};
	EXPECT_FALSE(anyKeyMatched(row, 0, 2));
	EXPECT_TRUE(anyKeyMatched(row, 0, 3));
	EXPECT_FALSE(anyKeyMatched(row, 3, 4));
	EXPECT_TRUE(anyKeyMatched(row, 3, 5));
	EXPECT_FALSE(anyKeyMatched(row, 2, 2));
}
