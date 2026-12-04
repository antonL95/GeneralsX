#pragma once

#include "RetailShader/Translator.h"

#include <compare>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace RetailShader
{

constexpr uint32_t translatorVersion = 3;

struct CacheKey
{
	uint64_t bytecode = 0;
	uint64_t check = 0;
	uint32_t tokens = 0;
	uint64_t options = 0;

	auto operator<=>(const CacheKey &) const = default;
};

struct CacheEntry
{
	Translation translation;
	std::vector<uint8_t> binary;
};

CacheKey cacheKey(std::span<const uint32_t> tokens, const Options &options);

using TranslateFunction =
	std::function<std::optional<Translation>(std::span<const uint32_t>, const Options &, std::string &)>;

class TranslationCache
{
public:
	const CacheEntry *find(const CacheKey &key) const;
	CacheEntry &insert(const CacheKey &key, CacheEntry entry);
	const CacheEntry *translateCached(std::span<const uint32_t> tokens, const Options &options, std::string &error);
	const CacheEntry *translateCached(std::span<const uint32_t> tokens, const Options &options,
		const TranslateFunction &translateFunction, std::string &error);
	std::vector<uint8_t> serialize() const;
	bool deserialize(std::span<const uint8_t> bytes, std::string &error);
	bool load(const std::filesystem::path &path, std::string &error);
	bool save(const std::filesystem::path &path, std::string &error) const;
	size_t size() const { return m_entries.size(); }
	void clear() { m_entries.clear(); }

private:
	std::map<CacheKey, CacheEntry> m_entries;
};

}
