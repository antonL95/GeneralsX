#include "RetailShader/ShaderLibrary.h"

#include <string>
#include <system_error>
#include <utility>

namespace RetailShader
{
namespace
{

constexpr uint64_t fixedVertexMarker = 1;
constexpr uint64_t fixedPixelMarker = 2;

CacheKey fixedCacheKey(uint64_t hash, bool pixel)
{
	CacheKey key;
	key.bytecode = hash;
	key.check = pixel ? fixedPixelMarker : fixedVertexMarker;
	return key;
}

}

ShaderLibrary::ShaderLibrary(std::filesystem::path cacheFile, TranslateFunction translate, FinishFunction finish,
	std::uintmax_t sizeLimit) :
	m_cacheFile(std::move(cacheFile)), m_translate(std::move(translate)), m_finish(std::move(finish)), m_sizeLimit(sizeLimit)
{
	std::error_code code;
	if (m_cacheFile.empty() || !std::filesystem::exists(m_cacheFile, code))
		return;
	if (m_cache.load(m_cacheFile, m_stats.loadError, m_sizeLimit))
	{
		m_stats.loaded = m_cache.size();
		return;
	}
	m_cache.clear();
	std::filesystem::remove(m_cacheFile, code);
}

const CacheEntry *ShaderLibrary::lookup(const CacheKey &key, std::string &error)
{
	if (const auto *entry = m_cache.find(key))
	{
		++m_stats.hits;
		return entry;
	}
	if (const auto failed = m_failed.find(key); failed != m_failed.end())
	{
		error = failed->second;
		return nullptr;
	}
	return nullptr;
}

const CacheEntry *ShaderLibrary::store(const CacheKey &key, std::optional<Translation> translation, std::string &error)
{
	if (!translation)
	{
		if (error.empty())
			error = "translation failed";
		m_failed.emplace(key, error);
		++m_stats.failures;
		return nullptr;
	}
	++m_stats.built;
	m_dirty = true;
	return &m_cache.insert(key, CacheEntry{std::move(*translation), {}});
}

const CacheEntry *ShaderLibrary::shaderFor(std::span<const uint32_t> tokens, const Options &options, std::string &error)
{
	error.clear();
	const CacheKey key = cacheKey(tokens, options);
	if (const auto *entry = lookup(key, error))
		return entry;
	if (!error.empty())
		return nullptr;
	return store(key, m_translate(tokens, options, error), error);
}

const CacheEntry *ShaderLibrary::fixedStage(uint64_t hash, bool pixel,
	const std::function<std::optional<Translation>(std::string &)> &build, std::string &error)
{
	const CacheKey key = fixedCacheKey(hash, pixel);
	if (const auto *entry = lookup(key, error))
		return entry;
	if (!error.empty())
		return nullptr;
	auto translation = build(error);
	if (translation && !m_finish(*translation, pixel, error))
		translation.reset();
	return store(key, std::move(translation), error);
}

std::optional<FixedProgram> ShaderLibrary::fixedFor(const FixedDrawState &state, bool pixelShaderBound, std::string &error)
{
	error.clear();
	const auto vertexKey = fixedVertexKey(state, !pixelShaderBound, error);
	if (!vertexKey)
		return std::nullopt;
	FixedProgram program;
	program.vertexKey = fixedKeyHash(*vertexKey);
	program.vertex = fixedStage(program.vertexKey, false,
		[&](std::string &failure) { return fixedVertexShader(*vertexKey, failure); }, error);
	if (!program.vertex)
		return std::nullopt;
	if (pixelShaderBound)
		return program;
	const auto pixelKey = fixedPixelKey(state, error);
	if (!pixelKey)
		return std::nullopt;
	program.pixelKey = fixedKeyHash(*pixelKey);
	program.pixel = fixedStage(program.pixelKey, true,
		[&](std::string &failure) { return fixedPixelShader(*pixelKey, failure); }, error);
	if (!program.pixel)
		return std::nullopt;
	return program;
}

void ShaderLibrary::fixedConstants(const FixedDrawState &state, bool pixelShaderBound, Constants &vertex, Constants &pixel)
{
	fixedVertexConstants(state, vertex);
	Constants fixedPixel{};
	fixedPixelConstants(state, fixedPixel);
	if (pixelShaderBound)
		pixel.fixed = fixedPixel.fixed;
	else
		pixel = fixedPixel;
}

bool ShaderLibrary::save(std::string &error)
{
	if (!m_dirty || m_cacheFile.empty())
		return true;
	std::error_code code;
	if (m_cacheFile.has_parent_path())
		std::filesystem::create_directories(m_cacheFile.parent_path(), code);
	const SaveResult result = m_cache.save(m_cacheFile, error, m_sizeLimit);
	if (result == SaveResult::failed)
		return false;
	m_dirty = false;
	if (result == SaveResult::saved)
		return true;
	std::filesystem::remove(m_cacheFile, code);
	if (++m_stats.dropped > 1)
	{
		error.clear();
		return true;
	}
	error = "shader cache passed " + std::to_string(m_sizeLimit >> 20) + " MB, the file is dropped and the next run rebuilds it";
	return false;
}

OpenedLibrary openShaderLibrary(const std::filesystem::path &folder, TranslateFunction translate, FinishFunction finish,
	std::uintmax_t sizeLimit)
{
	OpenedLibrary opened;
	std::error_code code;
	std::filesystem::create_directories(folder, code);
	opened.folderReady = !code && std::filesystem::is_directory(folder, code);
	if (opened.folderReady)
		opened.staleRemoved = removeStaleCaches(folder);
	opened.library = std::make_unique<ShaderLibrary>(opened.folderReady ? folder / cacheFileName() : std::filesystem::path(),
		std::move(translate), std::move(finish), sizeLimit);
	return opened;
}

}
