#include "RetailShader/Cache.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <vector>

namespace RetailShader
{
namespace
{

constexpr uint32_t cacheMagic = 0x43485352u;
constexpr uint32_t cacheFormat = 2;
constexpr std::string_view cacheFilePrefix = "retail-shader-v";
constexpr std::string_view cacheFileSuffix = ".cache";

uint64_t mix(uint64_t hash, uint8_t byte)
{
	return (hash ^ byte) * 0x100000001b3ull;
}

uint64_t optionsHash(const Options &options)
{
	uint64_t hash = 0xcbf29ce484222325ull;
	for (const auto kind : options.textureKinds)
		hash = mix(hash, static_cast<uint8_t>(kind));
	for (unsigned i = 0; i < 4; ++i)
		hash = mix(hash, static_cast<uint8_t>(options.projectedTextures >> (i * 8)));
	hash = mix(hash, options.clipPlanes ? 1 : 0);
	if (options.spirvWriter != SpirvWriter::Glslang)
		hash = mix(hash, static_cast<uint8_t>(options.spirvWriter));
	if (options.instance.requested())
	{
		for (unsigned i = 0; i < floatConstantCount; ++i)
			hash = mix(hash, options.instance.floats.test(i) ? 1 : 0);
		for (unsigned i = 0; i < 4; ++i)
			hash = mix(hash, static_cast<uint8_t>(options.instance.blockRegisters >> (i * 8)));
		hash = mix(hash, options.instance.forwardIndex ? 2 : 3);
		hash = mix(hash, options.instance.skinned);
		hash = mix(hash, options.instance.storage);
	}
	return hash;
}

class Writer
{
public:
	void u8(uint8_t value) { m_bytes.push_back(value); }
	void u32(uint32_t value)
	{
		for (unsigned i = 0; i < 4; ++i)
			m_bytes.push_back(static_cast<uint8_t>(value >> (i * 8)));
	}
	void u64(uint64_t value)
	{
		u32(static_cast<uint32_t>(value));
		u32(static_cast<uint32_t>(value >> 32));
	}
	void bytes(std::span<const uint8_t> data)
	{
		u32(static_cast<uint32_t>(data.size()));
		m_bytes.insert(m_bytes.end(), data.begin(), data.end());
	}
	void text(const std::string &value)
	{
		bytes({reinterpret_cast<const uint8_t *>(value.data()), value.size()});
	}
	void words(std::span<const uint32_t> data)
	{
		u32(static_cast<uint32_t>(data.size()));
		for (const uint32_t word : data)
			u32(word);
	}
	std::vector<uint8_t> take() { return std::move(m_bytes); }

private:
	std::vector<uint8_t> m_bytes;
};

class Reader
{
public:
	explicit Reader(std::span<const uint8_t> data) : m_data(data) {}

	uint8_t u8()
	{
		need(1);
		return m_data[m_at++];
	}
	uint32_t u32()
	{
		need(4);
		uint32_t value = 0;
		for (unsigned i = 0; i < 4; ++i)
			value |= uint32_t(m_data[m_at++]) << (i * 8);
		return value;
	}
	uint64_t u64()
	{
		const uint64_t low = u32();
		return low | (uint64_t(u32()) << 32);
	}
	std::vector<uint8_t> bytes()
	{
		const uint32_t size = u32();
		need(size);
		std::vector<uint8_t> value(m_data.begin() + m_at, m_data.begin() + m_at + size);
		m_at += size;
		return value;
	}
	std::vector<uint32_t> words()
	{
		std::vector<uint32_t> value(count(4));
		for (auto &word : value)
			word = u32();
		return value;
	}
	std::string text()
	{
		const auto value = bytes();
		return {value.begin(), value.end()};
	}
	uint32_t count(size_t smallest)
	{
		const uint32_t value = u32();
		if (smallest && value > (m_data.size() - m_at) / smallest)
			throw std::runtime_error("count past the end of the cache");
		return value;
	}
	bool done() const { return m_at == m_data.size(); }

private:
	void need(size_t size)
	{
		if (size > m_data.size() - m_at)
			throw std::runtime_error("truncated cache");
	}

	std::span<const uint8_t> m_data;
	size_t m_at = 0;
};

void writeInterface(Writer &writer, const Interface &interface)
{
	writer.u8(interface.pixel);
	writer.u32(interface.major);
	writer.u32(interface.minor);
	writer.u32(static_cast<uint32_t>(interface.inputs.size()));
	for (const auto &input : interface.inputs)
	{
		writer.u32(input.location);
		writer.u32(input.usage);
		writer.u32(input.usageIndex);
		writer.u8(input.declared);
	}
	writer.u32(static_cast<uint32_t>(interface.varyings.size()));
	for (const auto &varying : interface.varyings)
	{
		writer.u32(varying.location);
		writer.u32(varying.usage);
		writer.u32(varying.usageIndex);
	}
	writer.u32(static_cast<uint32_t>(interface.textures.size()));
	for (const auto &texture : interface.textures)
	{
		writer.u32(texture.slot);
		writer.u8(static_cast<uint8_t>(texture.kind));
		writer.u8(texture.vertexStage);
	}
	writer.u32(interface.floatConstantsUsed);
	writer.u32(interface.intConstantsUsed);
	writer.u32(interface.boolConstantsUsed);
	writer.u8(interface.relativeConstants);
	writer.u8(interface.writesDepth);
	writer.u8(interface.discards);
	writer.u8(interface.usesBumpMatrices);
	for (unsigned i = 0; i < floatConstantCount; i += 8)
	{
		uint8_t byte = 0;
		for (unsigned bit = 0; bit < 8; ++bit)
			byte |= static_cast<uint8_t>(interface.instanceRegisters.test(i + bit) ? 1u << bit : 0u);
		writer.u8(byte);
	}
	writer.u32(interface.instanceSlots);
	writer.u8(interface.instanceIndex);
	writer.u8(interface.skinned);
	writer.u8(interface.instanceStorage);
	writer.text(interface.instanceRefusal);
}

TextureKind readKind(uint8_t value)
{
	if (value > static_cast<uint8_t>(TextureKind::Volume))
		throw std::runtime_error("unknown texture kind in the cache");
	return static_cast<TextureKind>(value);
}

Interface readInterface(Reader &reader)
{
	Interface interface;
	interface.pixel = reader.u8();
	interface.major = reader.u32();
	interface.minor = reader.u32();
	for (uint32_t i = reader.count(13); i > 0; --i)
	{
		VertexInput input;
		input.location = reader.u32();
		input.usage = reader.u32();
		input.usageIndex = reader.u32();
		input.declared = reader.u8();
		interface.inputs.push_back(input);
	}
	for (uint32_t i = reader.count(12); i > 0; --i)
	{
		Varying varying;
		varying.location = reader.u32();
		varying.usage = reader.u32();
		varying.usageIndex = reader.u32();
		interface.varyings.push_back(varying);
	}
	for (uint32_t i = reader.count(6); i > 0; --i)
	{
		TextureUse texture;
		texture.slot = reader.u32();
		texture.kind = readKind(reader.u8());
		texture.vertexStage = reader.u8();
		interface.textures.push_back(texture);
	}
	interface.floatConstantsUsed = reader.u32();
	interface.intConstantsUsed = reader.u32();
	interface.boolConstantsUsed = reader.u32();
	interface.relativeConstants = reader.u8();
	interface.writesDepth = reader.u8();
	interface.discards = reader.u8();
	interface.usesBumpMatrices = reader.u8();
	for (unsigned i = 0; i < floatConstantCount; i += 8)
	{
		const uint8_t byte = reader.u8();
		for (unsigned bit = 0; bit < 8; ++bit)
			interface.instanceRegisters.set(i + bit, (byte >> bit) & 1u);
	}
	interface.instanceSlots = reader.u32();
	interface.instanceIndex = reader.u8();
	interface.skinned = reader.u8();
	interface.instanceStorage = reader.u8();
	interface.instanceRefusal = reader.text();
	return interface;
}

}

CacheKey cacheKey(std::span<const uint32_t> tokens, const Options &options)
{
	return cacheKey(tokens, tokenHashes(tokens), options);
}

CacheKey cacheKey(std::span<const uint32_t> tokens, const TokenHashes &hashes, const Options &options)
{
	CacheKey key;
	key.bytecode = hashes.bytecode;
	key.check = hashes.check;
	key.tokens = static_cast<uint32_t>(tokens.size());
	key.options = optionsHash(options);
	return key;
}

const CacheEntry *TranslationCache::find(const CacheKey &key) const
{
	const auto found = m_entries.find(key);
	return found == m_entries.end() ? nullptr : &found->second;
}

CacheEntry &TranslationCache::insert(const CacheKey &key, CacheEntry entry)
{
	entry.key = key;
	return m_entries.insert_or_assign(key, std::move(entry)).first->second;
}

const CacheEntry *TranslationCache::translateCached(std::span<const uint32_t> tokens, const Options &options,
	std::string &error)
{
	return translateCached(tokens, options,
		[](std::span<const uint32_t> code, const Options &settings, std::string &failure) {
			return translate(code, settings, failure);
		},
		error);
}

const CacheEntry *TranslationCache::translateCached(std::span<const uint32_t> tokens, const Options &options,
	const TranslateFunction &translateFunction, std::string &error)
{
	const CacheKey key = cacheKey(tokens, options);
	if (const auto *entry = find(key))
		return entry;
	auto translation = translateFunction(tokens, options, error);
	if (!translation)
		return nullptr;
	return &insert(key, CacheEntry{std::move(*translation), {}, key});
}

std::vector<uint8_t> TranslationCache::serialize() const
{
	Writer writer;
	writer.u32(cacheMagic);
	writer.u32(cacheFormat);
	writer.u32(translatorVersion);
	writer.u32(static_cast<uint32_t>(m_entries.size()));
	for (const auto &[key, entry] : m_entries)
	{
		writer.u64(key.bytecode);
		writer.u64(key.check);
		writer.u32(key.tokens);
		writer.u64(key.options);
		writer.text(entry.translation.text);
		writer.text(entry.translation.entry);
		writer.words(entry.translation.spirv);
		writeInterface(writer, entry.translation.shaderInterface);
		writer.bytes(entry.binary);
	}
	return writer.take();
}

bool TranslationCache::deserialize(std::span<const uint8_t> bytes, std::string &error)
{
	try
	{
		Reader reader(bytes);
		if (reader.u32() != cacheMagic)
			throw std::runtime_error("not a shader cache");
		if (reader.u32() != cacheFormat)
			throw std::runtime_error("cache format changed");
		if (reader.u32() != translatorVersion)
			throw std::runtime_error("cache made by another translator version");
		std::map<CacheKey, CacheEntry> entries;
		for (uint32_t i = reader.count(28); i > 0; --i)
		{
			CacheKey key;
			key.bytecode = reader.u64();
			key.check = reader.u64();
			key.tokens = reader.u32();
			key.options = reader.u64();
			CacheEntry entry;
			entry.translation.text = reader.text();
			entry.translation.entry = reader.text();
			entry.translation.spirv = reader.words();
			entry.translation.shaderInterface = readInterface(reader);
			entry.binary = reader.bytes();
			entry.key = key;
			entries.insert_or_assign(key, std::move(entry));
		}
		if (!reader.done())
			throw std::runtime_error("trailing bytes in the cache");
		m_entries = std::move(entries);
		return true;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return false;
	}
}

bool TranslationCache::load(const std::filesystem::path &path, std::string &error, std::uintmax_t limit)
{
	std::error_code code;
	const auto size = std::filesystem::file_size(path, code);
	if (code)
	{
		error = "cannot read " + path.string() + ": " + code.message();
		return false;
	}
	if (size > limit)
	{
		error = "cache file passes the size limit";
		return false;
	}
	std::vector<uint8_t> bytes(static_cast<size_t>(size));
	std::ifstream file(path, std::ios::binary);
	if (!file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
	{
		error = "cannot read " + path.string();
		return false;
	}
	return deserialize(bytes, error);
}

SaveResult TranslationCache::save(const std::filesystem::path &path, std::string &error, std::uintmax_t limit) const
{
	const auto bytes = serialize();
	if (bytes.size() > limit)
	{
		error = "cache passes the size limit";
		return SaveResult::overLimit;
	}
	auto temporary = path;
	temporary += ".tmp";
	{
		std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
		if (!file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())) ||
			!file.flush())
		{
			error = "cannot write " + temporary.string();
			return SaveResult::failed;
		}
	}
	std::error_code code;
	std::filesystem::rename(temporary, path, code);
	if (code)
	{
		std::filesystem::remove(temporary, code);
		error = "cannot replace " + path.string();
		return SaveResult::failed;
	}
	return SaveResult::saved;
}

std::string cacheFileName()
{
	return std::string(cacheFilePrefix) + std::to_string(translatorVersion) + std::string(cacheFileSuffix);
}

size_t removeStaleCaches(const std::filesystem::path &folder)
{
	const std::string current = cacheFileName();
	const std::string temporarySuffix = std::string(cacheFileSuffix) + ".tmp";
	std::vector<std::filesystem::path> stale;
	std::error_code code;
	for (std::filesystem::directory_iterator it(folder, code), end; !code && it != end; it.increment(code))
	{
		const std::string name = it->path().filename().string();
		if (name == current || !name.starts_with(cacheFilePrefix))
			continue;
		std::error_code kind;
		if ((name.ends_with(cacheFileSuffix) || name.ends_with(temporarySuffix)) && it->is_regular_file(kind))
			stale.push_back(it->path());
	}
	size_t removed = 0;
	for (const auto &path : stale)
	{
		std::error_code removal;
		if (std::filesystem::remove(path, removal))
			++removed;
	}
	return removed;
}

}
