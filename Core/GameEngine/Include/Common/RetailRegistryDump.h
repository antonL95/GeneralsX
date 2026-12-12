#pragma once

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

class MultiIniFieldParse;

namespace RetailRegistryDump
{
const char* environmentVariable();
void enterBlock(const char* keyword, const char* line);
void leaveBlock();
bool enterFields();
void leaveFields();
void captureFields(const void* object, const MultiIniFieldParse& tables);
bool isRequested();
void noteModuleFieldProc(const void* data, const void* proc);
const void* moduleFieldProc(const void* data);
void writeRegistryDump(const char* path);

std::string formatReal(double value);

struct LocomotorSetValues
{
	std::string set;
	std::string locomotor;
	float speed = 0;
};

struct PrerequisiteValues
{
	std::vector<std::string> units;
	std::vector<bool> unitOrWithPrevious;
	std::vector<std::string> sciences;
};

std::string prerequisiteText(const std::vector<PrerequisiteValues>& prerequisites);

struct ExperienceLevelValues
{
	std::string name;
	std::vector<std::string> targetNames;
	std::vector<std::string> upgrades;
	std::vector<std::string> attributeModifiers;
	std::vector<std::string> modelConditions;
	std::string levelUpFx;
	std::string levelUpOcl;
	std::string emotionType;
	int requiredExperience = 0;
	int experienceAward = 0;
	int experienceAwardOwnGuysDie = 0;
	int rank = 0;
	int tintPreColorTime = 0;
	int tintPostColorTime = 0;
	int tintSustainColorTime = 0;
	float tintFrequency = 0;
	float tintAmplitude = 0;
	float tintColor[3] = { 0, 0, 0 };
	bool showLevelUpTint = false;
	bool informUpdateModule = false;
	bool singlePlayerOnly = false;
	bool multiPlayerOnly = false;
	std::string decalTexture;
	std::string decalTexture2;
	std::string decalStyle;
	float decalOpacityMin = 0;
	float decalOpacityMax = 0;
	float decalOpacityThrobTime = 0;
	float decalMinRadius = 0;
	float decalMaxRadius = 0;
	int decalMaxSelectedUnits = 0;
	unsigned int decalColor = 0;
	float decalRotationsPerMinute = 0.0f;
	float decalSpiralAcceleration = 0.0f;
	bool decalOnlyVisibleToOwningPlayer = true;
};

struct DecodedField
{
	std::string value;
	const char* flags = "";
};

typedef DecodedField (*DecodeFn)(const unsigned char* field, const void* userData, const unsigned char* object);

DecodedField decodeIndexList(const unsigned char* field, const void* userData, const unsigned char* object);
DecodedField decodeByteIndexList(const unsigned char* field, const void* userData, const unsigned char* object);
DecodedField unresolvedEnum(int value);

template <class Entry>
DecodedField decodeLookupList(const unsigned char* field, const void* userData, const unsigned char*)
{
	int value;
	std::memcpy(&value, field, sizeof value);
	for (const Entry* entry = static_cast<const Entry*>(userData); entry && entry->name; ++entry)
		if (entry->value == value)
			return { entry->name };
	return unresolvedEnum(value);
}

struct ParserInfo
{
	const void* proc;
	const char* kind;
	DecodeFn decode;
	bool skipped;
};

struct Registration
{
	Registration(const void* proc, const char* kind, DecodeFn decode, bool skipped = false);
};

const std::vector<ParserInfo>& registeredParsers();
DecodedField decodeWith(const void* proc, const unsigned char* field, const void* userData, const unsigned char* object);

template <class Function>
const void* parserAddress(Function* function)
{
	return reinterpret_cast<const void*>(function);
}

std::string nameOrNull(const char* name);
unsigned originalDeathBits(unsigned bits, int engineOnlyType);
std::string soundText(const char* name);
std::string animationText(const char* state, unsigned duration, unsigned triggerTime);
std::string listText(const std::vector<std::string>& values, char separator);
std::string rangeText(int low, int high);

template <class Bits>
std::string flagText(const Bits& bits, const char* const* names, std::size_t count)
{
	std::vector<std::string> set;
	for (std::size_t i = 0; i < count && names[i]; ++i)
		if (bits.test(static_cast<int>(i)))
			set.push_back(names[i]);
	std::size_t named = 0;
	while (named < count && names[named])
		++named;
	if (named > 1 && set.size() == named)
		return "*";
	return listText(set, ' ');
}

struct FilterValues
{
	std::vector<std::string> rules;
	std::vector<std::string> included;
	std::vector<std::string> excluded;
};

std::string filterText(const FilterValues& filter);

template <class T>
const T& stored(const unsigned char* field)
{
	return *reinterpret_cast<const T*>(field);
}

template <class Items, class Text>
std::string joinedText(const Items& items, Text text, char separator = ';')
{
	std::vector<std::string> values;
	for (const auto& item : items)
		values.push_back(text(item));
	return listText(values, separator);
}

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
	Writer(std::string* sink, const ParserInfo* parsers, std::size_t parserCount);


	void writeHeader();
	void row(const std::string& store, const std::string& entry, const std::string& path, const std::string& field, const std::string& kind, const std::string& value, const std::string& flags);
	void scriptTemplate(const std::string& store, const std::string& internalName, const std::string& uiName, const std::string& uiName2, const std::string& helpText);
	void locomotorSet(const std::string& entry, const std::string& pathPrefix, const LocomotorSetValues& values);
	void experienceLevel(const ExperienceLevelValues& values);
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
	std::string* m_sink;
	const ParserInfo* m_parsers;
	std::size_t m_parserCount;
	std::size_t m_rows;
};

class CapturedBlocks
{
public:
	void begin(const std::string& store, const std::string& entry, bool append = false);
	bool isOpen() const { return m_open; }

	template <class Field>
	void finish(const ParserInfo* parsers, std::size_t parserCount, const std::vector<TableAt<Field>>& chain, const void* object, std::size_t objectSize);

	std::size_t flush(std::FILE* out) const;
	std::size_t flushMissing(std::FILE* out, const std::vector<std::string>& wanted) const;
	std::size_t rowCount() const;

private:
	struct Block
	{
		std::string rows;
		std::size_t count = 0;
	};

	std::map<std::pair<std::string, std::string>, Block> m_blocks;
	std::pair<std::string, std::string> m_current;
	bool m_open = false;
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

template <class Field>
void CapturedBlocks::finish(const ParserInfo* parsers, std::size_t parserCount, const std::vector<TableAt<Field>>& chain, const void* object, std::size_t objectSize)
{
	if (!m_open)
		return;
	Block& block = m_blocks[m_current];
	std::string rows;
	Writer writer(&rows, parsers, parserCount);
	writer.dumpChain(m_current.first, m_current.second, "", chain, object, objectSize);
	block.rows += rows;
	block.count += writer.rows();
}
}
