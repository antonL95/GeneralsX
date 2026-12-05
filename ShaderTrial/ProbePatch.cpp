#include "ProbePatch.h"

#include <algorithm>
#include <bit>
#include <functional>
#include <map>
#include <set>
#include <tuple>
#include <stdexcept>

namespace ShaderTrial
{

namespace
{

constexpr uint32_t opEntryPoint = 15;
constexpr uint32_t opExecutionMode = 16;
constexpr uint32_t opCapability = 17;
constexpr uint32_t opTypeInt = 21;
constexpr uint32_t opTypeFloat = 22;
constexpr uint32_t opTypeVector = 23;
constexpr uint32_t opTypeArray = 28;
constexpr uint32_t opTypePointer = 32;
constexpr uint32_t opConstant = 43;
constexpr uint32_t opConstantNull = 46;
constexpr uint32_t opExtInst = 12;
constexpr uint32_t opFunction = 54;
constexpr uint32_t opFunctionCall = 57;
constexpr uint32_t opLoopMerge = 246;
constexpr uint32_t opLabel = 248;
constexpr uint32_t opFunctionEnd = 56;
constexpr uint32_t opVariable = 59;
constexpr uint32_t opLoad = 61;
constexpr uint32_t opStore = 62;
constexpr uint32_t opAccessChain = 65;
constexpr uint32_t opInBoundsAccessChain = 66;
constexpr uint32_t opDecorate = 71;
constexpr uint32_t opMemberDecorate = 72;
constexpr uint32_t opCompositeConstruct = 80;
constexpr uint32_t opCompositeExtract = 81;
constexpr uint32_t opVectorShuffle = 79;
constexpr uint32_t opConvertSToF = 111;
constexpr uint32_t opFAdd = 129;
constexpr uint32_t opFSub = 131;
constexpr uint32_t opFMul = 133;
constexpr uint32_t opFDiv = 136;
constexpr uint32_t opSDiv = 135;
constexpr uint32_t opISub = 130;
constexpr uint32_t opIMul = 132;
constexpr uint32_t opShiftRightLogical = 194;
constexpr uint32_t opBitwiseAnd = 199;
constexpr uint32_t opReturn = 253;

constexpr uint32_t decorationBuiltIn = 11;
constexpr uint32_t decorationLocation = 30;
constexpr uint32_t builtInPosition = 0;
constexpr uint32_t builtInPointSize = 1;
constexpr uint32_t builtInClipDistance = 3;
constexpr uint32_t builtInFragDepth = 22;
constexpr uint32_t builtInVertexIndex = 42;
constexpr uint32_t capabilityClipDistance = 32;
constexpr uint32_t executionModeDepthReplacing = 12;
constexpr uint32_t storageInput = 1;
constexpr uint32_t storageOutput = 3;
constexpr uint32_t storagePrivate = 6;

uint32_t header(uint32_t opcode, size_t words)
{
	return static_cast<uint32_t>(words) << 16 | opcode;
}

struct Instruction
{
	uint32_t opcode;
	std::vector<uint32_t> words;
};

struct Found
{
	uint32_t variable;
	std::optional<uint32_t> member;
	uint32_t length = 1;
};

class Editor
{
public:
	explicit Editor(const std::vector<uint32_t> &code)
	{
		if (code.size() < 5 || code[0] != 0x07230203)
			throw std::runtime_error("not a SPIR-V module");
		m_header.assign(code.begin(), code.begin() + 5);
		m_bound = code[3];
		for (size_t at = 5; at < code.size();)
		{
			const uint32_t count = code[at] >> 16;
			if (count == 0 || at + count > code.size())
				throw std::runtime_error("broken instruction");
			m_list.push_back({code[at] & 0xffffu, std::vector<uint32_t>(code.begin() + at, code.begin() + at + count)});
			at += count;
		}
		size_t entries = 0;
		for (size_t i = 0; i < m_list.size(); ++i)
			if (m_list[i].opcode == opEntryPoint)
			{
				m_entry = i;
				++entries;
			}
		if (entries != 1)
			throw std::runtime_error("expected one entry point");
		m_function = m_list[m_entry].words[2];
	}

	std::vector<uint32_t> words() const
	{
		std::vector<uint32_t> out = m_header;
		out[3] = m_bound;
		for (const auto &instruction : m_list)
			out.insert(out.end(), instruction.words.begin(), instruction.words.end());
		return out;
	}

	uint32_t fresh() { return m_bound++; }

	bool hasCapability(uint32_t capability) const
	{
		return std::any_of(m_list.begin(), m_list.end(),
			[&](const Instruction &i) { return i.opcode == opCapability && i.words[1] == capability; });
	}

	const std::vector<uint32_t> *definition(uint32_t id) const
	{
		for (const auto &instruction : m_list)
			if (instruction.opcode >= opTypeInt && instruction.opcode <= opTypePointer && instruction.words[1] == id)
				return &instruction.words;
		return nullptr;
	}

	uint32_t arrayLength(uint32_t type) const
	{
		const auto *array = definition(type);
		if (!array || (array->at(0) & 0xffffu) != opTypeArray)
			return 1;
		for (const auto &instruction : m_list)
			if (instruction.opcode == opConstant && instruction.words[2] == array->at(3))
				return instruction.words[3];
		throw std::runtime_error("array length is not a constant");
	}

	const Instruction *variableDefinition(uint32_t id) const
	{
		for (const auto &instruction : m_list)
			if (instruction.opcode == opVariable && instruction.words[2] == id)
				return &instruction;
		return nullptr;
	}

	std::optional<Found> findBuiltIn(uint32_t builtIn, uint32_t storage) const
	{
		for (const auto &instruction : m_list)
		{
			const auto &w = instruction.words;
			if (instruction.opcode == opDecorate && w[2] == decorationBuiltIn && w[3] == builtIn)
			{
				const auto *variable = variableDefinition(w[1]);
				if (variable && variable->words[3] == storage)
				{
					const auto *pointer = definition(variable->words[1]);
					return Found{w[1], std::nullopt, pointer ? arrayLength(pointer->at(3)) : 1};
				}
			}
			if (instruction.opcode == opMemberDecorate && w[3] == decorationBuiltIn && w[4] == builtIn)
				for (const auto &variable : m_list)
				{
					if (variable.opcode != opVariable || variable.words[3] != storage)
						continue;
					const auto *pointer = definition(variable.words[1]);
					if (pointer && pointer->at(3) == w[1])
					{
						const auto *structure = definition(w[1]);
						return Found{variable.words[2], w[2], arrayLength(structure->at(2 + w[2]))};
					}
				}
		}
		return std::nullopt;
	}

	size_t globalsEnd() const
	{
		for (size_t i = 0; i < m_list.size(); ++i)
			if (m_list[i].opcode == opFunction)
				return i;
		return m_list.size();
	}

	size_t annotationsEnd() const
	{
		size_t last = 0;
		for (size_t i = 0; i < m_list.size(); ++i)
			if (m_list[i].opcode == opDecorate || m_list[i].opcode == opMemberDecorate)
				last = i + 1;
		if (last == 0)
			throw std::runtime_error("module without decorations");
		return last;
	}

	void appendGlobal(Instruction instruction)
	{
		m_list.insert(m_list.begin() + static_cast<std::ptrdiff_t>(globalsEnd()), std::move(instruction));
	}

	uint32_t type(std::vector<uint32_t> shape)
	{
		for (const auto &instruction : m_list)
		{
			if (instruction.opcode != shape[0] || instruction.words.size() != shape.size())
				continue;
			bool same = true;
			for (size_t i = 2; i < shape.size(); ++i)
				same &= instruction.words[i] == shape[i];
			if (same)
				return instruction.words[1];
		}
		const uint32_t id = fresh();
		std::vector<uint32_t> words{header(shape[0], shape.size()), id};
		words.insert(words.end(), shape.begin() + 2, shape.end());
		appendGlobal({shape[0], words});
		return id;
	}

	uint32_t constant(uint32_t resultType, uint32_t value)
	{
		const uint32_t id = fresh();
		appendGlobal({opConstant, {header(opConstant, 4), resultType, id, value}});
		return id;
	}

	uint32_t floatConstant(float value)
	{
		return constant(type({opTypeFloat, 0, 32}), std::bit_cast<uint32_t>(value));
	}

	void decorate(uint32_t id, uint32_t decoration, uint32_t value)
	{
		m_list.insert(m_list.begin() + static_cast<std::ptrdiff_t>(annotationsEnd()),
			{opDecorate, {header(opDecorate, 4), id, decoration, value}});
	}

	uint32_t variable(uint32_t pointerType, uint32_t storage)
	{
		const uint32_t id = fresh();
		appendGlobal({opVariable, {header(opVariable, 4), pointerType, id, storage}});
		return id;
	}

	void addToEntry(const std::vector<uint32_t> &interface)
	{
		auto &words = m_list[m_entry].words;
		words.insert(words.end(), interface.begin(), interface.end());
		words[0] = header(opEntryPoint, words.size());
	}

	void removeFromEntry(const std::set<uint32_t> &ids)
	{
		auto &words = m_list[m_entry].words;
		size_t at = 3;
		while (at < words.size())
		{
			const uint32_t word = words[at++];
			if (!(word & 0xff000000u) || !(word & 0x00ff0000u) || !(word & 0x0000ff00u) || !(word & 0x000000ffu))
				break;
		}
		words.erase(std::remove_if(words.begin() + static_cast<std::ptrdiff_t>(at), words.end(),
			[&](uint32_t id) { return ids.count(id) != 0; }), words.end());
		words[0] = header(opEntryPoint, words.size());
	}

	void removeIf(const std::function<bool(const Instruction &)> &predicate)
	{
		m_list.erase(std::remove_if(m_list.begin(), m_list.end(), predicate), m_list.end());
		for (size_t i = 0; i < m_list.size(); ++i)
			if (m_list[i].opcode == opEntryPoint)
				m_entry = i;
	}

	void beforeEntryReturns(const std::function<std::vector<Instruction>()> &body)
	{
		std::vector<Instruction> result;
		bool inEntry = false;
		size_t returns = 0;
		for (auto &instruction : m_list)
		{
			if (instruction.opcode == opFunction)
				inEntry = instruction.words[2] == m_function;
			if (inEntry && instruction.opcode == opReturn)
			{
				++returns;
				for (auto &extra : body())
					result.push_back(std::move(extra));
			}
			if (instruction.opcode == opFunctionEnd)
				inEntry = false;
			result.push_back(std::move(instruction));
		}
		if (returns == 0)
			throw std::runtime_error("entry function has no return");
		m_list = std::move(result);
		for (size_t i = 0; i < m_list.size(); ++i)
			if (m_list[i].opcode == opEntryPoint)
				m_entry = i;
	}

	std::vector<Instruction> &list() { return m_list; }

private:
	std::vector<uint32_t> m_header;
	std::vector<Instruction> m_list;
	uint32_t m_bound = 0;
	size_t m_entry = 0;
	uint32_t m_function = 0;
};

class Body
{
public:
	explicit Body(Editor &editor) : m_editor(editor) {}

	uint32_t emit(uint32_t opcode, uint32_t resultType, const std::vector<uint32_t> &operands)
	{
		const uint32_t id = m_editor.fresh();
		std::vector<uint32_t> words{header(opcode, 3 + operands.size()), resultType, id};
		words.insert(words.end(), operands.begin(), operands.end());
		m_out.push_back({opcode, words});
		return id;
	}

	void store(uint32_t pointer, uint32_t value)
	{
		m_out.push_back({opStore, {header(opStore, 3), pointer, value}});
	}

	uint32_t pointerTo(const Found &found, uint32_t pointerType, std::optional<uint32_t> element,
		const std::vector<uint32_t> &indices)
	{
		std::vector<uint32_t> chain;
		if (found.member)
			chain.push_back(indices.at(*found.member));
		if (element)
			chain.push_back(indices.at(*element));
		if (chain.empty())
			return found.variable;
		const uint32_t id = m_editor.fresh();
		std::vector<uint32_t> words{header(opAccessChain, 4 + chain.size()), pointerType, id, found.variable};
		words.insert(words.end(), chain.begin(), chain.end());
		m_out.push_back({opAccessChain, words});
		return id;
	}

	std::vector<Instruction> take() { return std::move(m_out); }

private:
	Editor &m_editor;
	std::vector<Instruction> m_out;
};

}

bool probeVertex(std::vector<uint32_t> &code, VertexProbe &probe, float centerShiftX, float centerShiftY, std::string &error)
{
	try
	{
		Editor editor(code);
		const auto position = editor.findBuiltIn(builtInPosition, storageOutput);
		if (!position)
			throw std::runtime_error("no position output");
		probe.clipDistances = editor.hasCapability(capabilityClipDistance);
		const auto clip = probe.clipDistances ? editor.findBuiltIn(builtInClipDistance, storageOutput) : std::nullopt;
		if (probe.clipDistances && !clip)
			throw std::runtime_error("clip capability without clip distances");
		auto pointSize = editor.findBuiltIn(builtInPointSize, storageOutput);
		probe.pointSize = pointSize.has_value();

		const uint32_t f32 = editor.type({opTypeFloat, 0, 32});
		const uint32_t i32 = editor.type({opTypeInt, 0, 32, 1});
		const uint32_t vec4 = editor.type({opTypeVector, 0, f32, 4});
		const uint32_t outVec4 = editor.type({opTypePointer, 0, storageOutput, vec4});
		const uint32_t outF32 = editor.type({opTypePointer, 0, storageOutput, f32});
		const uint32_t inI32 = editor.type({opTypePointer, 0, storageInput, i32});
		std::vector<uint32_t> indices;
		for (uint32_t i = 0; i < 8; ++i)
			indices.push_back(editor.constant(i32, i));
		const uint32_t three = editor.constant(i32, 3), seven = editor.constant(i32, 7), oneInt = editor.constant(i32, 1);
		const uint32_t four = editor.floatConstant(4.0f), spread = editor.floatConstant(0.05f);
		const uint32_t step = editor.floatConstant(2.0f / probeGridWidth);
		const uint32_t offsetX = editor.floatConstant(1.0f / probeGridWidth - 1.0f - centerShiftX);
		const uint32_t offsetY = editor.floatConstant(1.0f / probeGridHeight - 1.0f - centerShiftY);
		const uint32_t half = editor.floatConstant(0.5f), one = editor.floatConstant(1.0f), zero = editor.floatConstant(0.0f);

		std::vector<uint32_t> interface;
		const auto captureOutput = [&](uint32_t location) {
			const uint32_t id = editor.variable(outVec4, storageOutput);
			editor.decorate(id, decorationLocation, location);
			interface.push_back(id);
			return id;
		};
		const uint32_t positionCopy = captureOutput(probePositionLocation);
		std::vector<uint32_t> clipCopies;
		if (clip)
			for (uint32_t i = 0; i < 2; ++i)
				clipCopies.push_back(captureOutput(probeClipLocation + i));
		const uint32_t pointSizeCopy = pointSize ? captureOutput(probePointSizeLocation) : 0;
		if (!pointSize)
		{
			const uint32_t id = editor.variable(outF32, storageOutput);
			editor.decorate(id, decorationBuiltIn, builtInPointSize);
			interface.push_back(id);
			pointSize = Found{id, std::nullopt, 1};
		}
		const uint32_t vertexIndex = editor.variable(inI32, storageInput);
		editor.decorate(vertexIndex, decorationBuiltIn, builtInVertexIndex);
		interface.push_back(vertexIndex);
		editor.addToEntry(interface);

		editor.beforeEntryReturns([&]() {
			Body body(editor);
			const uint32_t positionPointer = body.pointerTo(*position, outVec4, std::nullopt, indices);
			body.store(positionCopy, body.emit(opLoad, vec4, {positionPointer}));
			if (clip)
			{
				std::vector<uint32_t> distances;
				for (uint32_t plane = 0; plane < 8; ++plane)
					if (plane < clip->length)
					{
						const uint32_t pointer = body.pointerTo(*clip, outF32, plane, indices);
						distances.push_back(body.emit(opLoad, f32, {pointer}));
						body.store(pointer, zero);
					}
					else
						distances.push_back(zero);
				for (uint32_t i = 0; i < 2; ++i)
					body.store(clipCopies[i], body.emit(opCompositeConstruct, vec4,
						{distances[i * 4], distances[i * 4 + 1], distances[i * 4 + 2], distances[i * 4 + 3]}));
			}
			const uint32_t sizePointer = body.pointerTo(*pointSize, outF32, std::nullopt, indices);
			if (pointSizeCopy)
				body.store(pointSizeCopy, body.emit(opCompositeConstruct, vec4,
					{body.emit(opLoad, f32, {sizePointer}), zero, zero, zero}));
			body.store(sizePointer, one);
			const uint32_t vertex = body.emit(opLoad, i32, {vertexIndex});
			const uint32_t index = body.emit(opSDiv, i32, {vertex, three});
			const uint32_t corner = body.emit(opISub, i32, {vertex, body.emit(opIMul, i32, {index, three})});
			const auto cornerOffset = [&](uint32_t bits) {
				const uint32_t unitStep = body.emit(opConvertSToF, f32, {bits});
				return body.emit(opFMul, f32, {body.emit(opFSub, f32, {body.emit(opFMul, f32, {unitStep, four}), one}), spread});
			};
			const uint32_t cornerX = cornerOffset(body.emit(opBitwiseAnd, i32, {corner, oneInt}));
			const uint32_t cornerY = cornerOffset(body.emit(opShiftRightLogical, i32, {corner, oneInt}));
			const uint32_t column = body.emit(opConvertSToF, f32, {body.emit(opBitwiseAnd, i32, {index, seven})});
			const uint32_t row = body.emit(opConvertSToF, f32, {body.emit(opShiftRightLogical, i32, {index, three})});
			const uint32_t x = body.emit(opFAdd, f32, {body.emit(opFAdd, f32, {body.emit(opFMul, f32, {column, step}), offsetX}), cornerX});
			const uint32_t y = body.emit(opFAdd, f32, {body.emit(opFAdd, f32, {body.emit(opFMul, f32, {row, step}), offsetY}), cornerY});
			body.store(positionPointer, body.emit(opCompositeConstruct, vec4, {x, y, half, one}));
			return body.take();
		});
		code = editor.words();
		return true;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return false;
	}
}

bool probePixel(std::vector<uint32_t> &code, uint32_t output, std::string &error)
{
	try
	{
		Editor editor(code);
		std::set<uint32_t> outputs;
		std::optional<uint32_t> selected;
		std::optional<uint32_t> depth;
		for (const auto &instruction : editor.list())
			if (instruction.opcode == opVariable && instruction.words[3] == storageOutput)
				outputs.insert(instruction.words[2]);
		for (const auto &instruction : editor.list())
		{
			if (instruction.opcode != opDecorate || !outputs.count(instruction.words[1]))
				continue;
			if (instruction.words[2] == decorationLocation && instruction.words[3] == output)
				selected = instruction.words[1];
			if (instruction.words[2] == decorationBuiltIn && instruction.words[3] == builtInFragDepth)
				depth = instruction.words[1];
		}
		if (output == probeDepthOutput)
			selected = depth;
		if (!selected)
			throw std::runtime_error("no pixel output " + std::to_string(output));

		const uint32_t f32 = editor.type({opTypeFloat, 0, 32});
		const uint32_t outF32 = editor.type({opTypePointer, 0, storageOutput, f32});
		uint32_t selectedPointee = 0;
		std::vector<Instruction> moved;
		std::map<uint32_t, uint32_t> privatePointers;
		std::set<uint32_t> derived(outputs.begin(), outputs.end());
		for (auto &instruction : editor.list())
			if ((instruction.opcode == opAccessChain || instruction.opcode == opInBoundsAccessChain) &&
				derived.count(instruction.words[3]))
				derived.insert(instruction.words[2]);
		const auto privatePointer = [&](uint32_t outputPointer) {
			if (const auto found = privatePointers.find(outputPointer); found != privatePointers.end())
				return found->second;
			const auto *shape = editor.definition(outputPointer);
			if (!shape)
				throw std::runtime_error("unknown output pointer type");
			const uint32_t pointee = shape->at(3);
			const uint32_t id = editor.type({opTypePointer, 0, storagePrivate, pointee});
			privatePointers[outputPointer] = id;
			return id;
		};
		for (auto &instruction : editor.list())
			if ((instruction.opcode == opAccessChain || instruction.opcode == opInBoundsAccessChain) &&
				derived.count(instruction.words[2]))
				instruction.words[1] = privatePointer(instruction.words[1]);
		std::map<uint32_t, uint32_t> outputTypes;
		for (auto &instruction : editor.list())
			if (instruction.opcode == opVariable && outputs.count(instruction.words[2]))
				outputTypes[instruction.words[2]] = instruction.words[1];
		for (const auto &[id, pointerType] : outputTypes)
		{
			const uint32_t privateType = privatePointer(pointerType);
			const uint32_t pointee = editor.definition(pointerType)->at(3);
			if (id == *selected)
				selectedPointee = pointee;
			const uint32_t null = editor.fresh();
			moved.push_back({opConstantNull, {header(opConstantNull, 3), pointee, null}});
			moved.push_back({opVariable, {header(opVariable, 5), privateType, id, storagePrivate, null}});
		}
		editor.removeIf([&](const Instruction &instruction) {
			if (instruction.opcode == opVariable && outputs.count(instruction.words[2]))
				return true;
			if (instruction.opcode == opDecorate && outputs.count(instruction.words[1]))
				return true;
			return instruction.opcode == opExecutionMode && instruction.words[2] == executionModeDepthReplacing;
		});
		editor.removeFromEntry(outputs);
		for (auto &instruction : moved)
			editor.appendGlobal(std::move(instruction));

		const auto *pointeeShape = editor.definition(selectedPointee);
		uint32_t components = 1;
		if (pointeeShape && (pointeeShape->at(0) & 0xffffu) == opTypeVector)
			components = pointeeShape->at(3);
		else if (selectedPointee != f32)
			throw std::runtime_error("pixel output is neither float nor float vector");
		std::vector<uint32_t> probes;
		for (uint32_t i = 0; i < 4; ++i)
		{
			const uint32_t id = editor.variable(outF32, storageOutput);
			editor.decorate(id, decorationLocation, i);
			probes.push_back(id);
		}
		editor.addToEntry(probes);
		const uint32_t zero = editor.floatConstant(0.0f);
		editor.beforeEntryReturns([&]() {
			Body body(editor);
			const uint32_t value = body.emit(opLoad, selectedPointee, {*selected});
			for (uint32_t i = 0; i < 4; ++i)
			{
				uint32_t part = zero;
				if (components == 1 && i == 0)
					part = value;
				else if (components > 1 && i < components)
					part = body.emit(opCompositeExtract, f32, {value, i});
				body.store(probes[i], part);
			}
			return body.take();
		});
		code = editor.words();
		return true;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return false;
	}
}

std::optional<std::string> mutateArithmetic(std::vector<uint32_t> &code, bool ulp, unsigned skip)
{
	static const std::pair<uint32_t, uint32_t> swaps[] = {
		{opFAdd, opFSub}, {opFSub, opFAdd}, {opFMul, opFAdd}, {opFDiv, opFMul}};
	std::map<uint32_t, std::string> names;
	for (size_t at = 5; at < code.size();)
	{
		const uint32_t count = code[at] >> 16;
		if (count == 0)
			break;
		if ((code[at] & 0xffffu) == 5 && count > 2)
			names[code[at + 1]] = std::string(reinterpret_cast<const char *>(&code[at + 2]));
		at += count;
	}
	uint32_t entry = 0;
	std::set<uint32_t> loaded, outputs;
	std::map<uint32_t, std::vector<std::pair<uint32_t, uint32_t>>> uses;
	std::map<uint32_t, std::vector<size_t>> operandUsers;
	std::map<uint32_t, size_t> definedAt;
	std::map<uint32_t, uint32_t> resultType, vectorSize;
	bool inFunctions = false;
	for (size_t at = 5; at < code.size();)
	{
		const uint32_t count = code[at] >> 16;
		if (count == 0)
			break;
		const uint32_t opcode = code[at] & 0xffffu;
		if (opcode == opTypeVector)
			vectorSize[code[at + 1]] = code[at + 3];
		if (opcode == opVariable && count >= 4 && code[at + 3] == storageOutput)
			outputs.insert(code[at + 2]);
		if (inFunctions && opcode >= opLoad && opcode < opLoopMerge && opcode != opStore && count >= 3)
		{
			resultType[code[at + 2]] = code[at + 1];
			definedAt[code[at + 2]] = at;
			for (size_t i = 3; i < count; ++i)
				operandUsers[code[at + i]].push_back(at);
		}
		else if (inFunctions && opcode == opStore)
			operandUsers[code[at + 2]].push_back(at);
		if (opcode == opEntryPoint)
			entry = code[at + 2];
		if (opcode == opFunction)
			inFunctions = true;
		if (inFunctions && opcode != opFunction && opcode != opFunctionEnd && opcode != opLabel)
		{
			if (opcode == opLoad || opcode == opAccessChain || opcode == opInBoundsAccessChain)
				loaded.insert(code[at + 3]);
			if (opcode == opStore)
			{
				uses[code[at + 2]].push_back({code[at + 1], 0});
				uses[code[at + 1]].push_back({0, 0});
			}
			else if (opcode == opFunctionCall)
				for (size_t i = 4; i < count; ++i)
				{
					loaded.insert(code[at + i]);
					uses[code[at + i]].push_back({0, 0});
				}
			else if (opcode == opExtInst)
				for (size_t i = 5; i < count; ++i)
					uses[code[at + i]].push_back({0, code[at + 2]});
			else if (opcode >= opLoad && opcode < opLoopMerge && count >= 3)
				for (size_t i = 3; i < count; ++i)
					uses[code[at + i]].push_back({0, code[at + 2]});
			else
				for (size_t i = 1; i < count; ++i)
					uses[code[at + i]].push_back({0, 0});
		}
		at += count;
	}
	const auto components = [&](uint32_t value) {
		const auto type = resultType.find(value);
		if (type == resultType.end())
			return 1u;
		const auto size = vectorSize.find(type->second);
		return size == vectorSize.end() ? 1u : size->second;
	};
	std::map<uint32_t, bool> deadMemo;
	std::function<bool(uint32_t, int)> deadValue;
	std::function<bool(uint32_t, uint32_t, int)> deadLane = [&](uint32_t vector, uint32_t lane, int depth) {
		if (depth > 64)
			return false;
		if (deadValue(vector, depth + 1))
			return true;
		for (const size_t at : operandUsers[vector])
		{
			const uint32_t opcode = code[at] & 0xffffu;
			const uint32_t count = code[at] >> 16;
			if (opcode == opVectorShuffle)
			{
				const uint32_t first = code[at + 3], second = code[at + 4], firstSize = components(first);
				for (uint32_t j = 0; j + 5 < count; ++j)
				{
					const uint32_t pick = code[at + 5 + j];
					const bool selected = (first == vector && pick == lane) || (second == vector && pick == firstSize + lane);
					if (selected && !deadLane(code[at + 2], j, depth + 1))
						return false;
				}
			}
			else if (opcode == opCompositeExtract && count == 5)
			{
				if (code[at + 4] == lane && !deadValue(code[at + 2], depth + 1))
					return false;
			}
			else
				return false;
		}
		return true;
	};
	deadValue = [&](uint32_t result, int depth) {
		if (depth > 64)
			return false;
		if (const auto found = deadMemo.find(result); found != deadMemo.end())
			return found->second;
		bool isDead = true;
		for (const auto &[storePointer, user] : uses[result])
		{
			if (storePointer)
				isDead = !loaded.count(storePointer) && !outputs.count(storePointer);
			else if (user != 0 && definedAt.count(user) && (code[definedAt[user]] & 0xffffu) == opCompositeConstruct)
			{
				const size_t at = definedAt[user];
				const uint32_t count = code[at] >> 16;
				uint32_t lane = 0;
				for (uint32_t i = 3; i < count && isDead; ++i)
				{
					const uint32_t part = code[at + i];
					const uint32_t width = components(part);
					if (part == result)
						isDead = width == 1 ? deadLane(user, lane, depth + 1) : deadValue(user, depth + 1);
					lane += width;
				}
			}
			else
				isDead = user != 0 && deadValue(user, depth + 1);
			if (!isDead)
				break;
		}
		deadMemo[result] = isDead;
		return isDead;
	};
	const auto dead = [&](uint32_t result) { return deadValue(result, 0); };
	if (!ulp)
	{
		std::vector<std::tuple<size_t, uint32_t, uint32_t>> candidates;
		for (const auto &[from, to] : swaps)
		{
			std::vector<size_t> found;
			uint32_t function = 0;
			for (size_t at = 5; at < code.size();)
			{
				const uint32_t count = code[at] >> 16;
				if (count == 0)
					break;
				if ((code[at] & 0xffffu) == opFunction)
					function = code[at + 2];
				if ((code[at] & 0xffffu) == from && function == entry && !dead(code[at + 2]))
					found.push_back(at);
				at += count;
			}
			for (auto at = found.rbegin(); at != found.rend(); ++at)
				candidates.emplace_back(*at, from, to);
		}
		if (skip >= candidates.size())
			return std::nullopt;
		const auto [at, from, to] = candidates[skip];
		code[at] = (code[at] & 0xffff0000u) | to;
		const auto name = names.find(entry);
		return std::to_string(from) + "->" + std::to_string(to) + " at word " + std::to_string(at) + " in " +
			(name == names.end() ? "function " + std::to_string(entry) : name->second);
	}
	std::map<uint32_t, size_t> floatConstants;
	std::set<uint32_t> floatTypes;
	for (size_t at = 5; at < code.size();)
	{
		const uint32_t count = code[at] >> 16;
		if (count == 0)
			break;
		const uint32_t opcode = code[at] & 0xffffu;
		if (opcode == opTypeFloat)
			floatTypes.insert(code[at + 1]);
		if (opcode == opConstant && count == 4 && floatTypes.count(code[at + 1]))
			floatConstants[code[at + 2]] = at + 3;
		at += count;
	}
	std::vector<std::pair<size_t, uint32_t>> choices;
	uint32_t function = 0;
	for (size_t at = 5; at < code.size();)
	{
		const uint32_t count = code[at] >> 16;
		if (count == 0)
			break;
		const uint32_t opcode = code[at] & 0xffffu;
		if (opcode == opFunction)
			function = code[at + 2];
		if (function == entry && (opcode == opFAdd || opcode == opFSub || opcode == opFMul || opcode == opFDiv) &&
			!dead(code[at + 2]))
			for (size_t i = 3; i < count; ++i)
				if (const auto found = floatConstants.find(code[at + i]); found != floatConstants.end())
					choices.emplace_back(found->second, code[at + i]);
		at += count;
	}
	if (skip >= choices.size())
		return std::nullopt;
	const auto *choice = &choices[choices.size() - 1 - skip];
	const uint32_t before = code[choice->first];
	code[choice->first] = before + 1;
	return "constant " + std::to_string(choice->second) + " bits " + std::to_string(before) + "->" + std::to_string(before + 1);
}

}
