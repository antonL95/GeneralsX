#pragma once

#include "RetailShader/TokenHash.h"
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

constexpr uint32_t translatorVersion = 5;
constexpr std::uintmax_t cacheFileLimit = 64u << 20;

enum class SaveResult
{
	saved,
	overLimit,
	failed,
};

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
	CacheKey key;
};

CacheKey cacheKey(std::span<const uint32_t> tokens, const TokenHashes &hashes, const Options &options);
CacheKey cacheKey(std::span<const uint32_t> tokens, const Options &options);
std::string cacheFileName();
size_t removeStaleCaches(const std::filesystem::path &folder);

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
	bool load(const std::filesystem::path &path, std::string &error, std::uintmax_t limit = cacheFileLimit);
	SaveResult save(const std::filesystem::path &path, std::string &error, std::uintmax_t limit = cacheFileLimit) const;
	size_t size() const { return m_entries.size(); }
	void clear() { m_entries.clear(); }

private:
	std::map<CacheKey, CacheEntry> m_entries;
};

}
