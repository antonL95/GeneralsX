#include "Common/RetailRegistryDump.h"

#include <algorithm>
#include <cstdlib>
#include <unordered_map>

namespace RetailRegistryDump
{
namespace
{
std::unordered_map<const void*, const void*>& moduleProcs()
{
	static std::unordered_map<const void*, const void*> procs;
	return procs;
}

const std::size_t kMaxRawBytes = 256;
const std::size_t kUnknownTailBytes = 8;

DecodedField decodeIndex(int value, const void* userData)
{
	const auto names = static_cast<const char* const*>(userData);
	if (names && value >= 0)
		for (int index = 0; names[index]; ++index)
			if (index == value)
				return { names[index] };
	return unresolvedEnum(value);
}
}

DecodedField unresolvedEnum(int value)
{
	return { std::to_string(value), "unresolved_enum" };
}

DecodedField decodeIndexList(const unsigned char* field, const void* userData)
{
	int value;
	std::memcpy(&value, field, sizeof value);
	return decodeIndex(value, userData);
}

DecodedField decodeByteIndexList(const unsigned char* field, const void* userData)
{
	return decodeIndex(*field, userData);
}

const char* environmentVariable()
{
	return "GENERALSX_REGISTRY_DUMP";
}

bool isRequested()
{
	static const bool requested = std::getenv(environmentVariable()) != nullptr;
	return requested;
}

void noteModuleFieldProc(const void* data, const void* proc)
{
	if (isRequested())
		moduleProcs()[data] = proc;
}

const void* moduleFieldProc(const void* data)
{
	const auto found = moduleProcs().find(data);
	return found == moduleProcs().end() ? nullptr : found->second;
}

Writer::Writer(std::FILE* out, const ParserInfo* parsers, std::size_t parserCount)
	: m_out(out), m_sink(nullptr), m_parsers(parsers), m_parserCount(parserCount), m_rows(0)
{
}

Writer::Writer(std::string* sink, const ParserInfo* parsers, std::size_t parserCount)
	: m_out(nullptr), m_sink(sink), m_parsers(parsers), m_parserCount(parserCount), m_rows(0)
{
}

void Writer::writeHeader()
{
	std::fputs("store\tentry\tpath\tfield\tkind\tvalue\tsource\tmap\tflags\n", m_out);
}

std::string Writer::clean(const std::string& text)
{
	std::string result = text;
	for (char& c : result)
		if (c == '\t' || c == '\n' || c == '\r')
			c = ' ';
	return result;
}

void Writer::row(const std::string& store, const std::string& entry, const std::string& path, const std::string& field, const std::string& kind, const std::string& value, const std::string& flags)
{
	const std::string line = clean(store) + '\t' + clean(entry) + '\t' + clean(path) + '\t' + clean(field) + '\t' + clean(kind) + '\t' + clean(value) + "\tours\t\t" + clean(flags) + '\n';
	if (m_sink)
		*m_sink += line;
	else
		std::fwrite(line.data(), 1, line.size(), m_out);
	++m_rows;
}

void Writer::scriptTemplate(const std::string& store, const std::string& internalName, const std::string& uiName, const std::string& uiName2, const std::string& helpText)
{
	row(store, internalName, "", "InternalName", "astr", internalName, "");
	row(store, internalName, "", "UIName", "astr", uiName, "");
	row(store, internalName, "", "UIName2", "astr", uiName2, "");
	row(store, internalName, "", "HelpText", "astr", helpText, "");
}

const ParserInfo* Writer::findParser(const void* proc) const
{
	for (std::size_t i = 0; i < m_parserCount; ++i)
		if (m_parsers[i].proc == proc)
			return &m_parsers[i];
	return nullptr;
}

void Writer::dumpSlots(const std::string& store, const std::string& entry, const std::string& path, const std::vector<Slot>& slots, const unsigned char* base, std::size_t objectSize)
{
	for (const Slot& slot : slots)
	{
		const ParserInfo* parser = findParser(slot.proc);
		if (parser && parser->skipped)
		{
			row(store, entry, path, slot.token, parser->kind, "", "skipped");
			continue;
		}
		if (parser && parser->decode)
		{
			const DecodedField decoded = parser->decode(base + slot.offset, slot.userData);
			row(store, entry, path, slot.token, parser->kind, decoded.value, decoded.flags);
			continue;
		}
		std::size_t length = objectSize > slot.offset ? objectSize - slot.offset : kUnknownTailBytes;
		for (const Slot& other : slots)
			if (other.offset > slot.offset)
				length = std::min(length, other.offset - slot.offset);
		length = std::min(length, kMaxRawBytes);
		static const char digits[] = "0123456789abcdef";
		std::string bytes = "bytes=";
		for (std::size_t i = 0; i < length; ++i)
		{
			bytes += digits[base[slot.offset + i] >> 4];
			bytes += digits[base[slot.offset + i] & 15];
		}
		row(store, entry, path, slot.token, "unmapped", bytes, "");
	}
}

void CapturedBlocks::begin(const std::string& store, const std::string& entry, bool append)
{
	m_current = std::make_pair(store, entry);
	if (!append)
		m_blocks[m_current] = Block();
	m_open = true;
}

std::size_t CapturedBlocks::flush(std::FILE* out) const
{
	std::size_t rows = 0;
	for (const auto& entry : m_blocks)
	{
		std::fwrite(entry.second.rows.data(), 1, entry.second.rows.size(), out);
		rows += entry.second.count;
	}
	return rows;
}

std::size_t CapturedBlocks::rowCount() const
{
	std::size_t rows = 0;
	for (const auto& entry : m_blocks)
		rows += entry.second.count;
	return rows;
}

std::size_t CapturedBlocks::flushMissing(std::FILE* out, const std::vector<std::string>& wanted) const
{
	std::size_t written = 0;
	for (const std::string& store : wanted)
	{
		bool present = false;
		for (const auto& entry : m_blocks)
			if (entry.first.first == store && entry.second.count > 0)
				present = true;
		if (present)
			continue;
		const std::string line = store + "\t\t\t\tmissing\t\tours\t\tmissing\n";
		std::fwrite(line.data(), 1, line.size(), out);
		++written;
	}
	return written;
}
}
