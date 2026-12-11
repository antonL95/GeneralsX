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
	: m_out(out), m_parsers(parsers), m_parserCount(parserCount), m_rows(0)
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
	std::fwrite(line.data(), 1, line.size(), m_out);
	++m_rows;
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
			row(store, entry, path, slot.token, parser->kind, parser->decode(base + slot.offset, slot.userData), "");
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
}
