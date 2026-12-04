#include "Big.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

namespace ShaderTrial
{
namespace
{

constexpr size_t maxIndexSize = 16u * 1024u * 1024u;

uint32_t bigEndian(const std::vector<uint8_t> &bytes, size_t offset)
{
	return uint32_t(bytes[offset]) << 24 | uint32_t(bytes[offset + 1]) << 16 |
		uint32_t(bytes[offset + 2]) << 8 | uint32_t(bytes[offset + 3]);
}

bool sameName(std::string_view a, std::string_view b)
{
	const auto fold = [](char c) {
		return c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	};
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
		[&](char x, char y) { return fold(x) == fold(y); });
}

}

std::optional<BigArchive> BigArchive::open(const std::string &path, std::string &error)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		error = "cannot open " + path;
		return std::nullopt;
	}
	file.seekg(0, std::ios::end);
	const auto fileSize = static_cast<uint64_t>(file.tellg());
	std::vector<uint8_t> bytes(16);
	file.seekg(0);
	if (fileSize < 16 || !file.read(reinterpret_cast<char *>(bytes.data()), 16))
	{
		error = "unexpected archive size";
		return std::nullopt;
	}
	const std::string_view magic(reinterpret_cast<const char *>(bytes.data()), 4);
	if (magic != "BIGF" && magic != "BIG4")
	{
		error = "not a BIG archive";
		return std::nullopt;
	}
	const auto indexEnd = bigEndian(bytes, 12);
	if (indexEnd < 16 || indexEnd > fileSize || indexEnd > maxIndexSize)
	{
		error = "invalid archive index size";
		return std::nullopt;
	}
	bytes.resize(indexEnd);
	if (!file.read(reinterpret_cast<char *>(bytes.data() + 16), indexEnd - 16))
	{
		error = "truncated archive index";
		return std::nullopt;
	}
	BigArchive archive;
	archive.m_path = path;
	const size_t size = indexEnd;
	const auto count = bigEndian(bytes, 8);
	size_t cursor = 16;
	for (uint32_t i = 0; i < count; ++i)
	{
		if (cursor + 9 > size)
		{
			error = "truncated archive index";
			return std::nullopt;
		}
		BigMember member{{}, bigEndian(bytes, cursor), bigEndian(bytes, cursor + 4)};
		cursor += 8;
		const auto end = std::find(bytes.begin() + static_cast<std::ptrdiff_t>(cursor), bytes.end(), 0);
		if (end == bytes.end() || std::distance(bytes.begin() + static_cast<std::ptrdiff_t>(cursor), end) > 260)
		{
			error = "invalid member name";
			return std::nullopt;
		}
		member.name.assign(bytes.begin() + static_cast<std::ptrdiff_t>(cursor), end);
		cursor = static_cast<size_t>(std::distance(bytes.begin(), end)) + 1;
		if (member.offset > fileSize || member.size > fileSize - member.offset)
		{
			error = "member outside archive";
			return std::nullopt;
		}
		archive.m_members.push_back(std::move(member));
	}
	return archive;
}

std::optional<std::vector<uint8_t>> BigArchive::read(std::string_view name) const
{
	for (const auto &member : m_members)
		if (sameName(member.name, name))
		{
			std::ifstream file(m_path, std::ios::binary);
			std::vector<uint8_t> bytes(member.size);
			file.seekg(member.offset);
			if (!file.read(reinterpret_cast<char *>(bytes.data()), member.size))
				return std::nullopt;
			return bytes;
		}
	return std::nullopt;
}

}
