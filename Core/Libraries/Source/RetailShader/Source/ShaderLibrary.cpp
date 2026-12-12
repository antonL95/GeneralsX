#include "RetailShader/ShaderLibrary.h"

#include "RetailShader/Bytecode.h"

#include <cstdio>
#include <string>
#include <system_error>
#include <utility>

namespace RetailShader
{
namespace
{

constexpr uint64_t fixedVertexMarker = 1;
constexpr uint64_t fixedPixelMarker = 2;
constexpr uint64_t fixedOwnWriterMarker = 4;

CacheKey fixedCacheKey(uint64_t hash, bool pixel, SpirvWriter writer, const InstanceRegisters &instance)
{
	CacheKey key;
	if (instance.requested())
	{
		Options options;
		options.instance = instance;
		key.options = cacheKey({}, options).options;
	}
	key.bytecode = hash;
	key.check = (pixel ? fixedPixelMarker : fixedVertexMarker) | (writer == SpirvWriter::Own ? fixedOwnWriterMarker : 0);
	return key;
}

std::string hex(uint64_t value)
{
	char text[17];
	std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(value));
	return text;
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
	return &m_cache.insert(key, CacheEntry{std::move(*translation), {}, key});
}

const CacheEntry *ShaderLibrary::entryFor(const std::function<CacheKey(SpirvWriter)> &keyFor, std::string_view labelKind, uint64_t labelHash,
	const BuildFunction &build, std::string &error)
{
	error.clear();
	const CacheKey key = keyFor(m_writer);
	if (const auto *entry = lookup(key, error))
		return entry;
	if (!error.empty())
		return nullptr;
	auto translation = build(m_writer, error);
	const CacheEntry *stored = store(key, std::move(translation), error);
	if (!stored && m_report)
		m_report("own SPIR-V writer refused " + std::string(labelKind) + hex(labelHash) + ": " + error);
	return stored;
}

const CacheEntry *ShaderLibrary::shaderFor(std::span<const uint32_t> tokens, const Options &options, std::string &error)
{
	return shaderFor(tokens, tokenHashes(tokens), options, error);
}

const CacheEntry *ShaderLibrary::shaderFor(std::span<const uint32_t> tokens, const TokenHashes &hashes, const Options &options,
	std::string &error)
{
	const auto withWriter = [&](SpirvWriter writer) {
		Options chosen = options;
		chosen.spirvWriter = writer;
		return chosen;
	};
	return entryFor([&](SpirvWriter writer) { return cacheKey(tokens, hashes, withWriter(writer)); }, "shader ", hashes.bytecode,
		[&](SpirvWriter writer, std::string &failure) { return m_translate(tokens, withWriter(writer), failure); }, error);
}

const CacheEntry *ShaderLibrary::fixedStage(uint64_t hash, bool pixel, const InstanceRegisters &instance,
	const std::function<std::optional<Translation>(const Options &, std::string &)> &build, std::string &error)
{
	error.clear();
	if (const auto *entry = lookup(fixedCacheKey(hash, pixel, m_writer, instance), error))
		return entry;
	if (!error.empty())
		return nullptr;
	return entryFor([&](SpirvWriter writer) { return fixedCacheKey(hash, pixel, writer, instance); },
		pixel ? "fixed pixel key " : "fixed vertex key ", hash,
		[&](SpirvWriter writer, std::string &failure) {
			Options options;
			options.spirvWriter = writer;
			options.instance = instance;
			auto translation = build(options, failure);
			if (translation && !m_finish(*translation, pixel, failure))
				translation.reset();
			return translation;
		},
		error);
}

std::optional<FixedProgram> ShaderLibrary::fixedFor(const FixedDrawState &state, bool pixelShaderBound, std::string &error,
	const InstanceRegisters &instance)
{
	error.clear();
	const auto vertexKey = fixedVertexKey(state, !pixelShaderBound, error);
	if (!vertexKey)
		return std::nullopt;
	FixedProgram program;
	program.vertexKey = fixedKeyHash(*vertexKey);
	program.vertex = fixedStage(program.vertexKey, false, instance,
		[&](const Options &options, std::string &failure) { return fixedVertexShader(*vertexKey, failure, options); }, error);
	if (!program.vertex)
		return std::nullopt;
	if (pixelShaderBound)
		return program;
	const auto pixelKey = fixedPixelKey(state, error);
	if (!pixelKey)
		return std::nullopt;
	program.pixelKey = fixedKeyHash(*pixelKey);
	program.pixel = fixedStage(program.pixelKey, true, {},
		[&](const Options &options, std::string &failure) { return fixedPixelShader(*pixelKey, failure, options); }, error);
	if (!program.pixel)
		return std::nullopt;
	return program;
}

void ShaderLibrary::fixedConstants(const FixedDrawState &state, bool pixelShaderBound, Constants &vertex, Constants &pixel)
{
	fixedVertexConstants(state, vertex);
	if (pixelShaderBound)
	{
		Constants fixedPixel{};
		fixedPixelConstants(state, fixedPixel);
		pixel.fixed = fixedPixel.fixed;
	}
	else
	{
		pixel.reset();
		fixedPixelConstants(state, pixel);
	}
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

std::optional<SpirvWriter> spirvWriterNamed(std::string_view name)
{
	if (name == "own")
		return SpirvWriter::Own;
	return std::nullopt;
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
