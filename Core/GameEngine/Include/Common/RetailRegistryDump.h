#pragma once

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

namespace RetailRegistryDump
{
const char* environmentVariable();
bool isRequested();
void noteModuleFieldProc(const void* data, const void* proc);
const void* moduleFieldProc(const void* data);
void writeRegistryDump(const char* path);

typedef std::string (*DecodeFn)(const unsigned char* field, const void* userData);

struct ParserInfo
{
	const void* proc;
	const char* kind;
	DecodeFn decode;
	bool skipped;
};

template <class Field>
struct TableAt
{
	const Field* table;
	unsigned baseOffset;
};

class Writer
{
public:
	Writer(std::FILE* out, const ParserInfo* parsers, std::size_t parserCount);

	void writeHeader();
	void row(const std::string& store, const std::string& entry, const std::string& path, const std::string& field, const std::string& kind, const std::string& value, const std::string& flags);
	std::size_t rows() const { return m_rows; }

	template <class Field>
	void dumpChain(const std::string& store, const std::string& entry, const std::string& path, const std::vector<TableAt<Field>>& chain, const void* object, std::size_t objectSize);

private:
	struct Slot
	{
		const char* token;
		const void* proc;
		const void* userData;
		std::size_t offset;
	};

	void dumpSlots(const std::string& store, const std::string& entry, const std::string& path, const std::vector<Slot>& slots, const unsigned char* base, std::size_t objectSize);
	const ParserInfo* findParser(const void* proc) const;
	static std::string clean(const std::string& text);

	std::FILE* m_out;
	const ParserInfo* m_parsers;
	std::size_t m_parserCount;
	std::size_t m_rows;
};

template <class Field>
void Writer::dumpChain(const std::string& store, const std::string& entry, const std::string& path, const std::vector<TableAt<Field>>& chain, const void* object, std::size_t objectSize)
{
	std::vector<Slot> slots;
	for (const TableAt<Field>& at : chain)
	{
		for (const Field* field = at.table; field && field->token; ++field)
		{
			bool seen = false;
			for (const Slot& slot : slots)
				if (std::string(slot.token) == field->token)
					seen = true;
			if (seen)
				continue;
			slots.push_back({ field->token, reinterpret_cast<const void*>(field->parse), field->userData, static_cast<std::size_t>(at.baseOffset) + static_cast<std::size_t>(field->offset) });
		}
	}
	dumpSlots(store, entry, path, slots, static_cast<const unsigned char*>(object), objectSize);
}
}
