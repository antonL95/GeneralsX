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
#include <string_view>

namespace RetailShader
{

using FinishFunction = std::function<bool(Translation &, bool pixel, std::string &)>;
using ReportFunction = std::function<void(const std::string &)>;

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
	size_t fallbacks = 0;
	std::string loadError;
};

class ShaderLibrary
{
public:
	ShaderLibrary(std::filesystem::path cacheFile, TranslateFunction translate, FinishFunction finish,
		std::uintmax_t sizeLimit = cacheFileLimit);

	const CacheEntry *shaderFor(std::span<const uint32_t> tokens, const Options &options, std::string &error);
	const CacheEntry *shaderFor(std::span<const uint32_t> tokens, const TokenHashes &hashes, const Options &options, std::string &error);
	std::optional<FixedProgram> fixedFor(const FixedDrawState &state, bool pixelShaderBound, std::string &error,
		const InstanceRegisters &instance = {});
	static void fixedConstants(const FixedDrawState &state, bool pixelShaderBound, Constants &vertex, Constants &pixel);
	const CacheEntry *entryForKey(const CacheKey &key) const { return m_cache.find(key); }
	bool save(std::string &error);
	const LibraryStats &stats() const { return m_stats; }
	void setWriter(SpirvWriter writer) { m_writer = writer; }
	SpirvWriter writer() const { return m_writer; }
	void setReport(ReportFunction report) { m_report = std::move(report); }

private:
	using BuildFunction = std::function<std::optional<Translation>(SpirvWriter, std::string &)>;

	const CacheEntry *lookup(const CacheKey &key, std::string &error);
	const CacheEntry *store(const CacheKey &key, std::optional<Translation> translation, std::string &error);
	const CacheEntry *entryFor(const std::function<CacheKey(SpirvWriter)> &keyFor, std::string_view labelKind, uint64_t labelHash,
		const BuildFunction &build, std::string &error);
	const CacheEntry *fixedStage(uint64_t hash, bool pixel, const InstanceRegisters &instance,
		const std::function<std::optional<Translation>(const Options &, std::string &)> &build, std::string &error);

	std::filesystem::path m_cacheFile;
	TranslateFunction m_translate;
	FinishFunction m_finish;
	TranslationCache m_cache;
	std::map<CacheKey, std::string> m_failed;
	std::map<CacheKey, CacheKey> m_fallbacks;
	SpirvWriter m_writer = SpirvWriter::Own;
	ReportFunction m_report;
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

std::optional<SpirvWriter> spirvWriterNamed(std::string_view name);

OpenedLibrary openShaderLibrary(const std::filesystem::path &folder, TranslateFunction translate, FinishFunction finish,
	std::uintmax_t sizeLimit = cacheFileLimit);

}
