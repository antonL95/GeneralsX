#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ShaderTrial
{

struct BigMember
{
	std::string name;
	uint32_t offset;
	uint32_t size;
};

class BigArchive
{
public:
	static std::optional<BigArchive> open(const std::string &path, std::string &error);

	const std::vector<BigMember> &members() const { return m_members; }
	std::optional<std::vector<uint8_t>> read(std::string_view name) const;

private:
	std::vector<uint8_t> m_bytes;
	std::vector<BigMember> m_members;
};

}
