#pragma once

#include "RetailShader/Cache.h"
#include "RetailShader/FixedDraw.h"
#include "RetailShader/FixedFunction.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>

namespace RetailShader
{

using FinishFunction = std::function<bool(Translation &, bool pixel, std::string &)>;

struct FixedProgram
{
	const CacheEntry *vertex = nullptr;
	const CacheEntry *pixel = nullptr;
	uint64_t vertexKey = 0;
	uint64_t pixelKey = 0;
};

struct LibraryStats
{
	size_t loaded = 0;
	size_t hits = 0;
	size_t built = 0;
	size_t failures = 0;
	size_t dropped = 0;
	std::string loadError;
};

class ShaderLibrary
{
public:
	ShaderLibrary(std::filesystem::path cacheFile, TranslateFunction translate, FinishFunction finish,
		std::uintmax_t sizeLimit = cacheFileLimit);

	const CacheEntry *shaderFor(std::span<const uint32_t> tokens, const Options &options, std::string &error);
	std::optional<FixedProgram> fixedFor(const FixedDrawState &state, bool pixelShaderBound, std::string &error);
	static void fixedConstants(const FixedDrawState &state, bool pixelShaderBound, Constants &vertex, Constants &pixel);
	bool save(std::string &error);
	const LibraryStats &stats() const { return m_stats; }

private:
	const CacheEntry *lookup(const CacheKey &key, std::string &error);
	const CacheEntry *store(const CacheKey &key, std::optional<Translation> translation, std::string &error);
	const CacheEntry *fixedStage(uint64_t hash, bool pixel, const std::function<std::optional<Translation>(std::string &)> &build,
		std::string &error);

	std::filesystem::path m_cacheFile;
	TranslateFunction m_translate;
	FinishFunction m_finish;
	TranslationCache m_cache;
	std::map<CacheKey, std::string> m_failed;
	LibraryStats m_stats;
	std::uintmax_t m_sizeLimit;
	bool m_dirty = false;
};

struct OpenedLibrary
{
	std::unique_ptr<ShaderLibrary> library;
	size_t staleRemoved = 0;
	bool folderReady = false;
};

OpenedLibrary openShaderLibrary(const std::filesystem::path &folder, TranslateFunction translate, FinishFunction finish,
	std::uintmax_t sizeLimit = cacheFileLimit);

}
