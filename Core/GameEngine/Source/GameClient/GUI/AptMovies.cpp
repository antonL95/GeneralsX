#include "PreRTS.h"

#include "GameClient/AptMovies.h"

#include "Common/file.h"
#include "Common/FileSystem.h"

#include <algorithm>
#include <cctype>

namespace
{
	std::vector<uint8_t> readAsset(const std::string &path)
	{
		File *file = TheFileSystem->openFile(path.c_str(), File::READ | File::BINARY);
		if (!file)
			return {};
		const Int size = file->size();
		std::vector<uint8_t> bytes;
		if (size > 0 && size <= 8 * 1024 * 1024)
		{
			bytes.resize(static_cast<size_t>(size));
			if (file->read(bytes.data(), size) != size)
				bytes.clear();
		}
		file->close();
		return bytes;
	}

	UnsignedInt word(const std::vector<uint8_t> &bytes, size_t pos)
	{
		if (pos + 4 > bytes.size())
			return 0;
		return UnsignedInt(bytes[pos]) | UnsignedInt(bytes[pos + 1]) << 8 | UnsignedInt(bytes[pos + 2]) << 16 | UnsignedInt(bytes[pos + 3]) << 24;
	}

	std::string text(const std::vector<uint8_t> &bytes, size_t pos)
	{
		const size_t start = word(bytes, pos);
		if (!start || start >= bytes.size())
			return {};
		const auto first = bytes.begin() + static_cast<std::ptrdiff_t>(start);
		const auto end = std::find(first, bytes.end(), uint8_t(0));
		return std::string(first, end);
	}

	std::string normalized(std::string_view name)
	{
		std::string result(name);
		if (result.size() > 4 && result.compare(result.size() - 4, 4, ".apt") == 0)
			result.resize(result.size() - 4);
		for (char &c : result)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return result;
	}

	bool safeName(const std::string &name)
	{
		return !name.empty() && name.size() <= 64 && name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
	}
}

AptMovies::Movie *AptMovies::load(const std::string &rawName)
{
	const std::string name = normalized(rawName);
	if (!safeName(name))
		return nullptr;
	auto found = m_movies.find(name);
	if (found != m_movies.end())
		return found->second.get();
	auto movie = std::make_unique<Movie>();
	for (const char *prefix : {"", "apt/"})
	{
		const std::string base = std::string(prefix) + name;
		movie->apt = readAsset(base + ".apt");
		if (movie->apt.empty())
			continue;
		movie->constants = readAsset(base + ".const");
		break;
	}
	Movie *result = nullptr;
	if (movie->apt.size() > 32 && movie->constants.size() >= 32)
	{
		movie->root = word(movie->constants, 20);
		const size_t root = movie->root;
		const size_t count = word(movie->apt, root + 20);
		const size_t table = word(movie->apt, root + 24);
		if (count <= 65536)
			for (size_t i = 0; i < count; ++i)
				movie->characters.push_back(word(movie->apt, table + 4 * i));
		const size_t imports = word(movie->apt, root + 40);
		const size_t importTable = word(movie->apt, root + 44);
		for (size_t i = 0; i < imports && i < 65536; ++i)
		{
			const size_t p = importTable + 16 * i;
			movie->imports.emplace(word(movie->apt, p + 8), std::pair{text(movie->apt, p), text(movie->apt, p + 4)});
		}
		const size_t exports = word(movie->apt, root + 48);
		const size_t exportTable = word(movie->apt, root + 52);
		for (size_t i = 0; i < exports && i < 65536; ++i)
		{
			const size_t p = exportTable + 8 * i;
			movie->exports.emplace(text(movie->apt, p), word(movie->apt, p + 4));
		}
		result = movie.get();
	}
	m_movies[name] = std::move(movie);
	return result;
}

const AptTimeline *AptMovies::timeline(std::string_view movieName, Int character)
{
	const std::string name = normalized(movieName);
	Movie *movie = load(name);
	if (!movie)
		return nullptr;
	auto found = movie->timelines.find(character);
	if (found != movie->timelines.end())
		return found->second.get();
	auto read = AptTimeline::read(movie->apt, movie->constants, static_cast<UnsignedInt>(character));
	std::unique_ptr<AptTimeline> stored;
	if (read)
	{
		stored = std::make_unique<AptTimeline>(std::move(*read));
		stored->setResolver(resolver(name));
		stored->setMovieName(name);
	}
	const AptTimeline *result = stored.get();
	movie->timelines[character] = std::move(stored);
	return result;
}

const AptTimeline *AptMovies::exported(std::string_view movieName, std::string_view exportName)
{
	Movie *movie = load(normalized(movieName));
	if (!movie)
		return nullptr;
	const auto found = movie->exports.find(std::string(exportName));
	return found == movie->exports.end() ? nullptr : resolve(normalized(movieName), static_cast<Int>(found->second));
}

AptTimeline::Resolver AptMovies::resolver(std::string_view movie)
{
	return [this, name = std::string(movie)](Int character) { return resolve(name, character); };
}

const AptTimeline *AptMovies::resolve(const std::string &movieName, Int character)
{
	Movie *movie = load(movieName);
	if (!movie || character < 0)
		return nullptr;
	const size_t index = static_cast<size_t>(character);
	if (index < movie->characters.size() && movie->characters[index] != 0)
	{
		if (movie->characters[index] == movie->root || index == 0)
			return nullptr;
		return timeline(movieName, character);
	}
	const auto entry = movie->imports.find(static_cast<UnsignedInt>(character));
	if (entry == movie->imports.end())
		return nullptr;
	Movie *owner = load(entry->second.first);
	if (!owner)
		return nullptr;
	const auto exportEntry = owner->exports.find(entry->second.second);
	if (exportEntry == owner->exports.end())
		return nullptr;
	return resolve(normalized(entry->second.first), static_cast<Int>(exportEntry->second));
}
