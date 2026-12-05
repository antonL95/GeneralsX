#include "SpirvShape.h"

#define SPV_ENABLE_UTILITY_CODE
#include <spirv/unified1/spirv.hpp>
#include <spirv-tools/libspirv.h>
#include <spirv-tools/optimizer.hpp>

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

namespace ShaderTrial
{
namespace
{
struct Operand
{
	bool id = false;
	std::vector<uint32_t> words;
};

struct Instruction
{
	uint32_t opcode = 0;
	uint32_t type = 0;
	uint32_t result = 0;
	uint32_t block = 0;
	std::vector<Operand> operands;
};

struct Module
{
	std::vector<Instruction> instructions;
	std::unordered_map<uint32_t, size_t> byResult;
	std::map<uint32_t, std::set<std::vector<uint32_t>>> decorations;
	std::map<uint32_t, std::set<std::vector<uint32_t>>> memberDecorations;
	std::map<uint32_t, size_t> functionVariableOrder;
	std::map<uint32_t, std::vector<uint32_t>> predecessors;
	std::map<uint32_t, uint32_t> headerOfMerge;
	std::map<uint32_t, const Instruction *> conditionalBranchOf;
	std::unordered_map<uint32_t, uint32_t> forwarded;

	uint32_t forward(uint32_t id) const
	{
		const auto found = forwarded.find(id);
		return found == forwarded.end() ? id : found->second;
	}

	const Instruction *find(uint32_t id) const
	{
		const auto found = byResult.find(id);
		return found == byResult.end() ? nullptr : &instructions[found->second];
	}
};

std::optional<std::vector<uint32_t>> outputLocation(const Module &module, uint32_t pointer)
{
	std::vector<uint32_t> chain;
	const Instruction *instruction = module.find(pointer);
	while (instruction != nullptr && (instruction->opcode == spv::OpAccessChain || instruction->opcode == spv::OpInBoundsAccessChain))
	{
		std::vector<uint32_t> indices;
		for (size_t index = 1; index < instruction->operands.size(); ++index)
		{
			const Instruction *constant = module.find(instruction->operands[index].words[0]);
			if (constant == nullptr || constant->opcode != spv::OpConstant)
				return std::nullopt;
			indices.push_back(constant->operands[0].words[0]);
		}
		chain.insert(chain.begin(), indices.begin(), indices.end());
		instruction = module.find(instruction->operands[0].words[0]);
	}
	if (instruction == nullptr || instruction->opcode != spv::OpVariable || instruction->operands[0].words[0] != spv::StorageClassOutput)
		return std::nullopt;
	chain.insert(chain.begin(), instruction->result);
	return chain;
}

bool isIdOperand(spv_operand_type_t type)
{
	return type == SPV_OPERAND_TYPE_ID || type == SPV_OPERAND_TYPE_SCOPE_ID || type == SPV_OPERAND_TYPE_MEMORY_SEMANTICS_ID;
}

spv_result_t addInstruction(void *user, const spv_parsed_instruction_t *parsed)
{
	auto &module = *static_cast<Module *>(user);
	Instruction instruction;
	instruction.opcode = parsed->opcode;
	instruction.type = parsed->type_id;
	instruction.result = parsed->result_id;
	for (uint16_t index = 0; index < parsed->num_operands; ++index)
	{
		const auto &operand = parsed->operands[index];
		if (operand.type == SPV_OPERAND_TYPE_RESULT_ID || operand.type == SPV_OPERAND_TYPE_TYPE_ID)
			continue;
		Operand kept;
		kept.id = isIdOperand(operand.type);
		kept.words.assign(parsed->words + operand.offset, parsed->words + operand.offset + operand.num_words);
		instruction.operands.push_back(std::move(kept));
	}
	if (instruction.result != 0)
		module.byResult[instruction.result] = module.instructions.size();
	module.instructions.push_back(std::move(instruction));
	return SPV_SUCCESS;
}

std::optional<Module> parseModule(const std::vector<uint32_t> &words, std::string &error)
{
	Module module;
	spv_context context = spvContextCreate(SPV_ENV_VULKAN_1_0);
	spv_diagnostic diagnostic = nullptr;
	const spv_result_t result = spvBinaryParse(context, &module, words.data(), words.size(), nullptr, addInstruction, &diagnostic);
	if (result != SPV_SUCCESS)
		error = diagnostic != nullptr ? diagnostic->error : "SPIR-V does not parse";
	spvDiagnosticDestroy(diagnostic);
	spvContextDestroy(context);
	if (result != SPV_SUCCESS)
		return std::nullopt;
	uint32_t block = 0;
	for (auto &instruction : module.instructions)
	{
		if (instruction.opcode == spv::OpLabel)
			block = instruction.result;
		instruction.block = block;
		if (instruction.opcode == spv::OpDecorate)
		{
			std::vector<uint32_t> decoration;
			for (size_t index = 1; index < instruction.operands.size(); ++index)
				decoration.insert(decoration.end(), instruction.operands[index].words.begin(), instruction.operands[index].words.end());
			module.decorations[instruction.operands[0].words[0]].insert(decoration);
		}
		else if (instruction.opcode == spv::OpMemberDecorate)
		{
			std::vector<uint32_t> decoration;
			for (size_t index = 1; index < instruction.operands.size(); ++index)
				decoration.insert(decoration.end(), instruction.operands[index].words.begin(), instruction.operands[index].words.end());
			module.memberDecorations[instruction.operands[0].words[0]].insert(decoration);
		}
		else if (instruction.opcode == spv::OpVariable && instruction.operands[0].words[0] == spv::StorageClassFunction)
			module.functionVariableOrder.emplace(instruction.result, module.functionVariableOrder.size());
		else if (instruction.opcode == spv::OpSelectionMerge)
			module.headerOfMerge[instruction.operands[0].words[0]] = block;
		else if (instruction.opcode == spv::OpBranch)
			module.predecessors[instruction.operands[0].words[0]].push_back(block);
		else if (instruction.opcode == spv::OpBranchConditional)
		{
			module.predecessors[instruction.operands[1].words[0]].push_back(block);
			module.predecessors[instruction.operands[2].words[0]].push_back(block);
			module.conditionalBranchOf[block] = &instruction;
		}
		else if (instruction.opcode == spv::OpSwitch)
			for (size_t index = 1; index < instruction.operands.size(); index += index == 1 ? 1 : 2)
				module.predecessors[instruction.operands[index].words[0]].push_back(block);
	}
	std::map<std::vector<uint32_t>, uint32_t> stored;
	uint32_t storedBlock = 0;
	for (const auto &instruction : module.instructions)
	{
		if (instruction.block != storedBlock)
		{
			stored.clear();
			storedBlock = instruction.block;
		}
		if (instruction.opcode != spv::OpStore && instruction.opcode != spv::OpLoad)
			continue;
		const auto key = outputLocation(module, instruction.operands[0].words[0]);
		if (!key)
			continue;
		if (instruction.opcode == spv::OpStore)
		{
			for (auto entry = stored.begin(); entry != stored.end();)
			{
				const size_t shared = std::min(entry->first.size(), key->size());
				const bool overlaps = std::equal(entry->first.begin(), entry->first.begin() + shared, key->begin());
				entry = overlaps ? stored.erase(entry) : std::next(entry);
			}
			stored[*key] = instruction.operands[1].words[0];
		}
		else if (const auto found = stored.find(*key); found != stored.end())
			module.forwarded[instruction.result] = found->second;
	}
	return module;
}

constexpr uint32_t wholeValue = 0xffffffffu;

bool plumbing(uint32_t opcode)
{
	return opcode == spv::OpVectorShuffle || opcode == spv::OpCompositeInsert || opcode == spv::OpCompositeConstruct ||
		opcode == spv::OpCompositeExtract || opcode == spv::OpConstantComposite;
}

uint32_t componentCount(const Module &module, uint32_t type)
{
	const Instruction *instruction = module.find(type);
	return instruction != nullptr && instruction->opcode == spv::OpTypeVector ? instruction->operands[1].words[0] : 0;
}

std::pair<uint32_t, uint32_t> component(const Module &module, uint32_t id, uint32_t index)
{
	for (;;)
	{
		id = module.forward(id);
		const Instruction *instruction = module.find(id);
		if (instruction == nullptr)
			return {id, index};
		if (instruction->opcode == spv::OpVectorShuffle && index != wholeValue)
		{
			const uint32_t pick = instruction->operands[2 + index].words[0];
			if (pick == wholeValue)
				return {0, wholeValue};
			const uint32_t first = instruction->operands[0].words[0];
			const uint32_t firstCount = componentCount(module, module.find(first) != nullptr ? module.find(first)->type : 0);
			if (pick < firstCount)
				id = first, index = pick;
			else
				id = instruction->operands[1].words[0], index = pick - firstCount;
		}
		else if (instruction->opcode == spv::OpCompositeInsert && index != wholeValue && instruction->operands.size() == 3 &&
			componentCount(module, instruction->type) != 0)
		{
			if (instruction->operands[2].words[0] == index)
				id = instruction->operands[0].words[0], index = wholeValue;
			else
				id = instruction->operands[1].words[0];
		}
		else if ((instruction->opcode == spv::OpCompositeConstruct || instruction->opcode == spv::OpConstantComposite) && index != wholeValue &&
			componentCount(module, instruction->type) != 0)
		{
			uint32_t remaining = index;
			bool found = false;
			for (const auto &operand : instruction->operands)
			{
				const Instruction *part = module.find(operand.words[0]);
				const uint32_t width = part != nullptr ? std::max(componentCount(module, part->type), 1u) : 1u;
				if (remaining < width)
				{
					id = operand.words[0];
					index = width == 1 && (part == nullptr || componentCount(module, part->type) == 0) ? wholeValue : remaining;
					found = true;
					break;
				}
				remaining -= width;
			}
			if (!found)
				return {id, index};
		}
		else if (instruction->opcode == spv::OpCompositeExtract && index == wholeValue && instruction->operands.size() == 2)
		{
			const Instruction *vector = module.find(instruction->operands[0].words[0]);
			if (vector == nullptr || componentCount(module, vector->type) == 0)
				return {id, index};
			id = instruction->operands[0].words[0];
			index = instruction->operands[1].words[0];
		}
		else
			return {id, index};
	}
}

bool perComponent(const Instruction &instruction)
{
	switch (instruction.opcode)
	{
	case spv::OpFAdd:
	case spv::OpFSub:
	case spv::OpFMul:
	case spv::OpFDiv:
	case spv::OpFMod:
	case spv::OpFRem:
	case spv::OpFNegate:
	case spv::OpIAdd:
	case spv::OpISub:
	case spv::OpIMul:
	case spv::OpSNegate:
	case spv::OpFOrdEqual:
	case spv::OpFOrdNotEqual:
	case spv::OpFOrdLessThan:
	case spv::OpFOrdLessThanEqual:
	case spv::OpFOrdGreaterThan:
	case spv::OpFOrdGreaterThanEqual:
	case spv::OpFUnordEqual:
	case spv::OpFUnordNotEqual:
	case spv::OpFUnordLessThan:
	case spv::OpFUnordLessThanEqual:
	case spv::OpFUnordGreaterThan:
	case spv::OpFUnordGreaterThanEqual:
	case spv::OpIEqual:
	case spv::OpINotEqual:
	case spv::OpSLessThan:
	case spv::OpSGreaterThan:
	case spv::OpLogicalAnd:
	case spv::OpLogicalOr:
	case spv::OpLogicalNot:
	case spv::OpLogicalEqual:
	case spv::OpLogicalNotEqual:
	case spv::OpSelect:
	case spv::OpConvertFToS:
	case spv::OpConvertSToF:
	case spv::OpBitcast:
	case spv::OpIsNan:
	case spv::OpIsInf:
		return true;
	case spv::OpExtInst:
		switch (instruction.operands[1].words[0])
		{
		case 1:
		case 2:
		case 3:
		case 4:
		case 6:
		case 8:
		case 9:
		case 10:
		case 26:
		case 27:
		case 28:
		case 29:
		case 30:
		case 31:
		case 32:
		case 37:
		case 40:
		case 43:
		case 46:
		case 48:
		case 49:
		case 50:
			return true;
		default:
			return false;
		}
	default:
		return false;
	}
}

bool commutative(uint32_t opcode)
{
	switch (opcode)
	{
	case spv::OpFAdd:
	case spv::OpFMul:
	case spv::OpIAdd:
	case spv::OpIMul:
	case spv::OpLogicalAnd:
	case spv::OpLogicalOr:
	case spv::OpLogicalEqual:
	case spv::OpLogicalNotEqual:
	case spv::OpIEqual:
	case spv::OpINotEqual:
	case spv::OpFOrdEqual:
	case spv::OpFOrdNotEqual:
	case spv::OpFUnordEqual:
	case spv::OpFUnordNotEqual:
	case spv::OpBitwiseAnd:
	case spv::OpBitwiseOr:
	case spv::OpBitwiseXor:
	case spv::OpDot:
		return true;
	default:
		return false;
	}
}

struct Location
{
	uint32_t variable = 0;
	std::vector<std::pair<bool, uint32_t>> indices;
};

std::optional<Location> locationOf(const Module &module, uint32_t load, uint32_t index)
{
	const Instruction *instruction = module.find(load);
	if (instruction == nullptr || instruction->opcode != spv::OpLoad)
		return std::nullopt;
	Location location;
	if (index != wholeValue)
		location.indices.emplace_back(true, index);
	const Instruction *pointer = module.find(instruction->operands[0].words[0]);
	while (pointer != nullptr && (pointer->opcode == spv::OpAccessChain || pointer->opcode == spv::OpInBoundsAccessChain))
	{
		for (size_t operand = pointer->operands.size() - 1; operand >= 1; --operand)
		{
			const Instruction *constant = module.find(pointer->operands[operand].words[0]);
			if (constant != nullptr && constant->opcode == spv::OpConstant)
				location.indices.insert(location.indices.begin(), {true, constant->operands[0].words[0]});
			else
				location.indices.insert(location.indices.begin(), {false, pointer->operands[operand].words[0]});
		}
		pointer = module.find(pointer->operands[0].words[0]);
	}
	if (pointer == nullptr || pointer->opcode != spv::OpVariable)
		return std::nullopt;
	location.variable = pointer->result;
	return location;
}

struct Diamond
{
	uint32_t condition = 0;
	uint32_t whenTrue = 0;
	uint32_t whenFalse = 0;
};

std::optional<bool> armOf(const Module &module, uint32_t header, uint32_t trueLabel, uint32_t falseLabel, uint32_t merge, uint32_t parent)
{
	if (parent == header)
	{
		if (trueLabel == merge)
			return true;
		if (falseLabel == merge)
			return false;
		return std::nullopt;
	}
	uint32_t current = parent;
	for (int step = 0; step < 256; ++step)
	{
		if (current == trueLabel)
			return true;
		if (current == falseLabel)
			return false;
		const auto found = module.predecessors.find(current);
		if (current == header || found == module.predecessors.end() || found->second.empty())
			return std::nullopt;
		current = found->second.front();
	}
	return std::nullopt;
}

std::optional<Diamond> diamondOf(const Module &module, const Instruction &phi)
{
	if (phi.opcode != spv::OpPhi || phi.operands.size() != 4)
		return std::nullopt;
	const auto split = [&](uint32_t header) -> std::optional<Diamond> {
		const auto branch = module.conditionalBranchOf.find(header);
		if (branch == module.conditionalBranchOf.end())
			return std::nullopt;
		const uint32_t trueLabel = branch->second->operands[1].words[0];
		const uint32_t falseLabel = branch->second->operands[2].words[0];
		Diamond diamond;
		diamond.condition = branch->second->operands[0].words[0];
		for (size_t index = 0; index < 4; index += 2)
		{
			const auto arm = armOf(module, header, trueLabel, falseLabel, phi.block, phi.operands[index + 1].words[0]);
			if (!arm)
				return std::nullopt;
			(*arm ? diamond.whenTrue : diamond.whenFalse) = phi.operands[index].words[0];
		}
		if (diamond.whenTrue == 0 || diamond.whenFalse == 0)
			return std::nullopt;
		return diamond;
	};
	if (const auto header = module.headerOfMerge.find(phi.block); header != module.headerOfMerge.end())
		if (const auto diamond = split(header->second))
			return diamond;
	uint32_t current = phi.operands[1].words[0];
	for (int step = 0; step < 256; ++step)
	{
		if (const auto diamond = split(current))
			return diamond;
		const auto found = module.predecessors.find(current);
		if (found == module.predecessors.end() || found->second.empty())
			return std::nullopt;
		current = found->second.front();
	}
	return std::nullopt;
}

std::string opName(uint32_t opcode)
{
	return spv::OpToString(static_cast<spv::Op>(opcode));
}

std::string wordsText(const std::vector<uint32_t> &words)
{
	std::string text;
	for (const uint32_t word : words)
		text += (text.empty() ? "" : ",") + std::to_string(word);
	return text;
}

class Comparer
{
public:
	Comparer(const Module &own, const Module &reference) : m_own(own), m_reference(reference) {}

	bool same(uint32_t ownId, uint32_t referenceId)
	{
		ownId = m_own.forward(ownId);
		referenceId = m_reference.forward(referenceId);
		const auto pair = std::make_pair(ownId, referenceId);
		if (const auto known = m_memo.find(pair); known != m_memo.end())
		{
			if (!known->second && !m_quiet && m_difference.empty())
				m_difference = m_failures[pair];
			if (!known->second)
				m_lastFailure = m_failures[pair];
			return known->second;
		}
		const Instruction *own = m_own.find(ownId);
		const Instruction *reference = m_reference.find(referenceId);
		if (own == nullptr || reference == nullptr)
			return fail(own == nullptr ? "own id without definition" : "glslang id without definition");
		if (const auto active = m_inProgress.find(pair); active != m_inProgress.end())
		{
			m_shallowestAssumption = std::min(m_shallowestAssumption, active->second);
			return true;
		}
		const size_t depth = m_inProgress.size();
		m_inProgress.emplace(pair, depth);
		const size_t outerAssumption = m_shallowestAssumption;
		m_shallowestAssumption = noAssumption;
		m_path.push_back(opName(own->opcode));
		const bool result = plumbing(own->opcode) || plumbing(reference->opcode)
			? sameComponents(*own, *reference, ownId, referenceId)
			: sameInstruction(*own, *reference, ownId, referenceId);
		m_path.pop_back();
		m_inProgress.erase(pair);
		const bool settled = m_shallowestAssumption >= depth;
		if (!result || settled)
			m_memo[pair] = result;
		if (!result)
			m_failures[pair] = m_lastFailure;
		m_shallowestAssumption = std::min(outerAssumption, settled ? noAssumption : m_shallowestAssumption);
		return result;
	}

	const std::string &difference() const
	{
		return m_difference;
	}

	unsigned selectsAgainstBranches() const
	{
		return static_cast<unsigned>(m_selectPairs.size());
	}

	bool fail(const std::string &what)
	{
		const size_t first = m_path.size() > 8 ? m_path.size() - 8 : 0;
		std::string path = first != 0 ? "..." : "";
		for (size_t index = first; index < m_path.size(); ++index)
			path += (path.empty() ? "" : " > ") + m_path[index];
		m_lastFailure = (path.empty() ? "" : path + ": ") + what;
		if (m_difference.empty() && !m_quiet)
			m_difference = m_lastFailure;
		return false;
	}

private:
	bool sameComponents(const Instruction &own, const Instruction &reference, uint32_t ownId, uint32_t referenceId)
	{
		if (!same(own.type, reference.type))
			return false;
		const uint32_t count = componentCount(m_own, own.type);
		for (uint32_t index = 0; index < std::max(count, 1u); ++index)
		{
			const uint32_t start = count == 0 ? wholeValue : index;
			const auto [ownSource, ownIndex] = component(m_own, ownId, start);
			const auto [referenceSource, referenceIndex] = component(m_reference, referenceId, start);
			const std::string where = count == 0 ? "" : "component " + std::to_string(index) + ": ";
			if (ownSource == ownId && referenceSource == referenceId && ownIndex == start)
				return sameInstruction(own, reference, ownId, referenceId);
			if (!sameResolved({ownSource, ownIndex}, {referenceSource, referenceIndex}, where))
				return false;
		}
		return true;
	}

	using Lane = std::pair<uint32_t, uint32_t>;

	bool sameResolved(Lane own, Lane reference, const std::string &where)
	{
		if ((own.first == 0) != (reference.first == 0))
			return fail(where + "undefined on one side");
		if (own.first == 0)
			return true;
		if (own.second == reference.second)
			return same(own.first, reference.first);
		const auto ownLocation = locationOf(m_own, own.first, own.second);
		const auto referenceLocation = locationOf(m_reference, reference.first, reference.second);
		if (ownLocation && referenceLocation)
			return sameLocation(*ownLocation, *referenceLocation);
		return sameLane(own, reference, where);
	}

	bool sameLane(Lane own, Lane reference, const std::string &where)
	{
		const auto key = std::make_pair(own, reference);
		if (const auto known = m_laneMemo.find(key); known != m_laneMemo.end())
		{
			if (!known->second && !m_quiet && m_difference.empty())
				m_difference = m_laneFailures[key];
			return known->second;
		}
		const bool result = sameLaneUncached(own, reference, where);
		m_laneMemo[key] = result;
		if (!result)
			m_laneFailures[key] = m_lastFailure;
		return result;
	}

	bool sameThroughIdenticalArms(Lane own, const Instruction &phi, uint32_t referenceIndex)
	{
		const auto diamond = diamondOf(m_reference, phi);
		if (!diamond)
			return false;
		const auto referenceLane = [&](uint32_t id) {
			const Instruction *part = m_reference.find(id);
			return component(m_reference, id, part != nullptr && componentCount(m_reference, part->type) != 0 ? referenceIndex : wholeValue);
		};
		const bool quiet = m_quiet;
		m_quiet = true;
		const bool matched = sameResolved(own, referenceLane(diamond->whenTrue), "") && sameResolved(own, referenceLane(diamond->whenFalse), "");
		m_quiet = quiet;
		return matched;
	}

	bool sameLaneUncached(Lane own, Lane reference, const std::string &where)
	{
		const Instruction *ownInstruction = m_own.find(own.first);
		const Instruction *referenceInstruction = m_reference.find(reference.first);
		const auto mismatch = [&] {
			return fail(where + "from component " + std::to_string(own.second) + " vs " + std::to_string(reference.second) +
				(ownInstruction != nullptr && referenceInstruction != nullptr
					? " (" + opName(ownInstruction->opcode) + " vs " + opName(referenceInstruction->opcode) + ")"
					: ""));
		};
		if (ownInstruction != nullptr && referenceInstruction != nullptr && referenceInstruction->opcode == spv::OpPhi &&
			ownInstruction->opcode != spv::OpPhi && sameThroughIdenticalArms(own, *referenceInstruction, reference.second))
			return true;
		if (ownInstruction != nullptr && referenceInstruction != nullptr && referenceInstruction->opcode == spv::OpPhi &&
			(ownInstruction->opcode == spv::OpSelect || ownInstruction->opcode == spv::OpLogicalOr || ownInstruction->opcode == spv::OpLogicalAnd))
			if (const auto diamond = diamondOf(m_reference, *referenceInstruction))
			{
				const auto ownLane = [&](uint32_t id) {
					const Instruction *part = m_own.find(id);
					return component(m_own, id, part != nullptr && componentCount(m_own, part->type) != 0 ? own.second : wholeValue);
				};
				const auto referenceLane = [&](uint32_t id) {
					const Instruction *part = m_reference.find(id);
					return component(m_reference, id, part != nullptr && componentCount(m_reference, part->type) != 0 ? reference.second : wholeValue);
				};
				m_selectPairs.insert({own.first, reference.first});
				m_path.push_back(opName(ownInstruction->opcode) + " lane against branch");
				bool result;
				if (ownInstruction->opcode == spv::OpSelect)
					result = sameSelectOrNested(ownInstruction->operands[0].words[0], ownInstruction->operands[1].words[0],
						ownInstruction->operands[2].words[0], *diamond, ownLane, referenceLane);
				else
					result = sameShortCircuit(ownInstruction->opcode == spv::OpLogicalOr, ownInstruction->operands[0].words[0],
						ownInstruction->operands[1].words[0], *diamond, ownLane, referenceLane);
				m_path.pop_back();
				return result;
			}
		if (ownInstruction == nullptr || referenceInstruction == nullptr || ownInstruction->opcode != referenceInstruction->opcode ||
			own.second != wholeValue && reference.second != wholeValue || !perComponent(*ownInstruction) ||
			ownInstruction->operands.size() != referenceInstruction->operands.size())
			return mismatch();
		m_path.push_back(opName(ownInstruction->opcode) + " lane");
		const auto operandsMatch = [&](bool swapped) {
			for (size_t index = 0; index < ownInstruction->operands.size(); ++index)
			{
				const auto &ownOperand = ownInstruction->operands[index];
				const size_t other = swapped && index < 2 ? 1 - index : index;
				const auto &referenceOperand = referenceInstruction->operands[other];
				if (ownOperand.id != referenceOperand.id)
					return fail("operand kinds differ");
				if (!ownOperand.id)
				{
					if (ownOperand.words != referenceOperand.words)
						return fail("literal " + wordsText(ownOperand.words) + " vs " + wordsText(referenceOperand.words));
					continue;
				}
				const Instruction *ownPart = m_own.find(ownOperand.words[0]);
				const Instruction *referencePart = m_reference.find(referenceOperand.words[0]);
				const bool ownVector = ownPart != nullptr && componentCount(m_own, ownPart->type) != 0;
				const bool referenceVector = referencePart != nullptr && componentCount(m_reference, referencePart->type) != 0;
				const auto ownLane = component(m_own, ownOperand.words[0], ownVector ? own.second : wholeValue);
				const auto referenceLane = component(m_reference, referenceOperand.words[0], referenceVector ? reference.second : wholeValue);
				if (!sameResolved(ownLane, referenceLane, ""))
					return false;
			}
			return true;
		};
		bool result;
		if (commutative(ownInstruction->opcode) && ownInstruction->operands.size() == 2)
		{
			const bool quiet = m_quiet;
			m_quiet = true;
			result = operandsMatch(false) || operandsMatch(true);
			m_quiet = quiet;
			if (!result)
				operandsMatch(false);
		}
		else
			result = operandsMatch(false);
		m_path.pop_back();
		return result;
	}

	bool sameLocation(const Location &own, const Location &reference)
	{
		if (!same(own.variable, reference.variable))
			return false;
		if (own.indices.size() != reference.indices.size())
			return fail("load depth " + std::to_string(own.indices.size()) + " vs " + std::to_string(reference.indices.size()));
		for (size_t index = 0; index < own.indices.size(); ++index)
		{
			if (own.indices[index].first != reference.indices[index].first)
				return fail("constant against dynamic load index");
			if (own.indices[index].first ? own.indices[index].second != reference.indices[index].second
										 : !same(own.indices[index].second, reference.indices[index].second))
				return fail("load index " + std::to_string(index) + " differs");
		}
		return true;
	}

	bool sameDecorations(uint32_t ownId, uint32_t referenceId)
	{
		const auto empty = std::set<std::vector<uint32_t>>{};
		const auto ownFound = m_own.decorations.find(ownId);
		const auto referenceFound = m_reference.decorations.find(referenceId);
		const auto &ownSet = ownFound == m_own.decorations.end() ? empty : ownFound->second;
		const auto &referenceSet = referenceFound == m_reference.decorations.end() ? empty : referenceFound->second;
		if (ownSet != referenceSet)
			return fail("decorations differ");
		const auto ownMembers = m_own.memberDecorations.find(ownId);
		const auto referenceMembers = m_reference.memberDecorations.find(referenceId);
		const auto &ownMemberSet = ownMembers == m_own.memberDecorations.end() ? empty : ownMembers->second;
		const auto &referenceMemberSet = referenceMembers == m_reference.memberDecorations.end() ? empty : referenceMembers->second;
		if (ownMemberSet != referenceMemberSet)
			return fail("member decorations differ");
		return true;
	}

	bool sameOperands(const std::vector<Operand> &own, const std::vector<Operand> &reference, size_t first)
	{
		for (size_t index = first; index < own.size(); ++index)
		{
			if (own[index].id != reference[index].id)
				return fail("operand kinds differ");
			if (own[index].id)
			{
				if (!same(own[index].words[0], reference[index].words[0]))
					return false;
			}
			else if (own[index].words != reference[index].words)
				return fail("literal " + wordsText(own[index].words) + " vs " + wordsText(reference[index].words));
		}
		return true;
	}

	bool sameSwapped(const Instruction &own, const Instruction &reference)
	{
		const bool quiet = m_quiet;
		m_quiet = true;
		const bool result = same(own.operands[0].words[0], reference.operands[1].words[0]) && same(own.operands[1].words[0], reference.operands[0].words[0]);
		m_quiet = quiet;
		return result;
	}

	using LaneOf = std::function<Lane(uint32_t)>;

	bool sameShortCircuit(bool isOr, uint32_t ownFirst, uint32_t ownSecond, const Diamond &diamond, const LaneOf &ownLane, const LaneOf &referenceLane)
	{
		const auto skipValue = [&](uint32_t value) {
			const Instruction *constant = m_reference.find(referenceLane(value).first);
			if (constant != nullptr && constant->opcode == (isOr ? spv::OpConstantTrue : spv::OpConstantFalse))
				return true;
			return sameResolved(ownLane(ownFirst), referenceLane(value), "");
		};
		const bool quiet = m_quiet;
		m_quiet = true;
		bool matched = sameResolved(ownLane(ownFirst), referenceLane(diamond.condition), "") &&
			(isOr ? skipValue(diamond.whenTrue) && sameResolved(ownLane(ownSecond), referenceLane(diamond.whenFalse), "")
				  : skipValue(diamond.whenFalse) && sameResolved(ownLane(ownSecond), referenceLane(diamond.whenTrue), ""));
		if (!matched)
		{
			const Instruction *negation = m_reference.find(referenceLane(diamond.condition).first);
			matched = negation != nullptr && negation->opcode == spv::OpLogicalNot &&
				sameResolved(ownLane(ownFirst), referenceLane(negation->operands[0].words[0]), "") &&
				(isOr ? sameResolved(ownLane(ownSecond), referenceLane(diamond.whenTrue), "") && skipValue(diamond.whenFalse)
					  : skipValue(diamond.whenTrue) && sameResolved(ownLane(ownSecond), referenceLane(diamond.whenFalse), ""));
		}
		m_quiet = quiet;
		return matched || fail(std::string(isOr ? "||" : "&&") + " against a branch that is not a short circuit of the same operands");
	}

	bool sameNestedSelect(uint32_t ownCondition, uint32_t ownTrue, uint32_t ownFalse, const Diamond &outer, const LaneOf &ownLane, const LaneOf &referenceLane)
	{
		const Instruction *combined = m_own.find(ownLane(ownCondition).first);
		if (combined == nullptr || (combined->opcode != spv::OpLogicalAnd && combined->opcode != spv::OpLogicalOr))
			return fail("select condition against nested branches");
		const bool isAnd = combined->opcode == spv::OpLogicalAnd;
		const Instruction *innerPhi = m_reference.find(referenceLane(isAnd ? outer.whenTrue : outer.whenFalse).first);
		const auto inner = innerPhi != nullptr ? diamondOf(m_reference, *innerPhi) : std::nullopt;
		if (!inner)
			return fail(std::string(isAnd ? "&&" : "||") + " against a branch without a nested branch");
		return sameResolved(ownLane(combined->operands[0].words[0]), referenceLane(outer.condition), "") &&
			sameResolved(ownLane(combined->operands[1].words[0]), referenceLane(inner->condition), "") &&
			sameResolved(ownLane(ownTrue), referenceLane(inner->whenTrue), "") &&
			sameResolved(ownLane(ownFalse), referenceLane(inner->whenFalse), "") &&
			sameResolved(ownLane(isAnd ? ownFalse : ownTrue), referenceLane(isAnd ? outer.whenFalse : outer.whenTrue), "");
	}

	bool sameSelectOrNested(uint32_t ownCondition, uint32_t ownTrue, uint32_t ownFalse, const Diamond &diamond, const LaneOf &ownLane, const LaneOf &referenceLane)
	{
		const auto direct = [&] {
			return sameResolved(ownLane(ownCondition), referenceLane(diamond.condition), "") &&
				sameResolved(ownLane(ownTrue), referenceLane(diamond.whenTrue), "") &&
				sameResolved(ownLane(ownFalse), referenceLane(diamond.whenFalse), "");
		};
		const bool quiet = m_quiet;
		m_quiet = true;
		bool matched = direct();
		std::string nestedFailure;
		if (!matched)
		{
			matched = sameNestedSelect(ownCondition, ownTrue, ownFalse, diamond, ownLane, referenceLane);
			nestedFailure = m_lastFailure;
		}
		m_quiet = quiet;
		if (matched)
			return true;
		const bool hadDifference = !m_difference.empty();
		direct();
		if (!hadDifference && !m_difference.empty())
			m_difference += " (as nested branches: " + nestedFailure + ")";
		return false;
	}

	std::optional<bool> sameSelectAndBranch(const Instruction &own, const Instruction &reference, uint32_t ownId, uint32_t referenceId)
	{
		if (reference.opcode != spv::OpPhi || own.opcode == spv::OpPhi)
			return std::nullopt;
		const auto diamond = diamondOf(m_reference, reference);
		if (!diamond)
			return std::nullopt;
		if (sameThroughIdenticalArms({ownId, wholeValue}, reference, wholeValue))
			return true;
		const LaneOf whole = [](uint32_t id) { return Lane{id, wholeValue}; };
		if (const uint32_t count = componentCount(m_own, own.type); own.opcode == spv::OpSelect && count != 0)
		{
			if (!same(own.type, reference.type))
				return false;
			m_selectPairs.insert({ownId, referenceId});
			for (uint32_t index = 0; index < count; ++index)
				if (!sameLane({ownId, index}, {referenceId, index}, "component " + std::to_string(index) + ": "))
					return false;
			return true;
		}
		if (own.opcode == spv::OpSelect)
		{
			m_selectPairs.insert({ownId, referenceId});
			return sameSelectOrNested(own.operands[0].words[0], own.operands[1].words[0], own.operands[2].words[0], *diamond, whole, whole);
		}
		if (own.opcode == spv::OpLogicalOr || own.opcode == spv::OpLogicalAnd)
		{
			m_selectPairs.insert({ownId, referenceId});
			return sameShortCircuit(own.opcode == spv::OpLogicalOr, own.operands[0].words[0], own.operands[1].words[0], *diamond, whole, whole);
		}
		return std::nullopt;
	}

	static std::optional<std::vector<uint32_t>> constantBits(const Module &module, const Instruction &instruction)
	{
		if (instruction.opcode == spv::OpConstant)
			return instruction.operands[0].words;
		if (instruction.opcode != spv::OpBitcast)
			return std::nullopt;
		const Instruction *source = module.find(instruction.operands[0].words[0]);
		if (source == nullptr || source->opcode != spv::OpConstant)
			return std::nullopt;
		return source->operands[0].words;
	}

	bool sameInstruction(const Instruction &own, const Instruction &reference, uint32_t ownId, uint32_t referenceId)
	{
		if (own.opcode != reference.opcode)
		{
			const auto ownBits = constantBits(m_own, own);
			const auto referenceBits = constantBits(m_reference, reference);
			if (ownBits && referenceBits)
			{
				if (!same(own.type, reference.type))
					return false;
				return *ownBits == *referenceBits || fail("constant bits " + wordsText(*ownBits) + " vs " + wordsText(*referenceBits));
			}
		}
		if (const auto matched = sameSelectAndBranch(own, reference, ownId, referenceId))
			return *matched;
		if (own.opcode != reference.opcode)
			return fail(opName(own.opcode) + " vs " + opName(reference.opcode));
		if (own.opcode == spv::OpLabel)
			return true;
		if ((own.type == 0) != (reference.type == 0))
			return fail("result type presence differs");
		if (own.type != 0 && !same(own.type, reference.type))
			return false;
		if (own.operands.size() != reference.operands.size())
			return fail("operand count " + std::to_string(own.operands.size()) + " vs " + std::to_string(reference.operands.size()));
		if (own.opcode == spv::OpVariable)
		{
			if (own.operands[0].words != reference.operands[0].words)
				return fail("storage class differs");
			if (own.operands[0].words[0] == spv::StorageClassFunction &&
				m_own.functionVariableOrder.at(ownId) != m_reference.functionVariableOrder.at(referenceId))
				return fail("function variable order differs");
			return sameDecorations(ownId, referenceId) && sameOperands(own.operands, reference.operands, 1);
		}
		if (own.opcode == spv::OpTypeStruct && !sameDecorations(ownId, referenceId))
			return false;
		if (commutative(own.opcode) && own.operands.size() == 2)
		{
			const bool quiet = m_quiet;
			m_quiet = true;
			const bool straight = sameOperands(own.operands, reference.operands, 0);
			m_quiet = quiet;
			if (straight || sameSwapped(own, reference))
				return true;
			return sameOperands(own.operands, reference.operands, 0);
		}
		return sameOperands(own.operands, reference.operands, 0);
	}

	const Module &m_own;
	const Module &m_reference;
	std::map<std::pair<uint32_t, uint32_t>, bool> m_memo;
	static constexpr size_t noAssumption = static_cast<size_t>(-1);
	std::map<std::pair<uint32_t, uint32_t>, size_t> m_inProgress;
	size_t m_shallowestAssumption = noAssumption;
	std::map<std::pair<uint32_t, uint32_t>, std::string> m_failures;
	std::map<std::pair<std::pair<uint32_t, uint32_t>, std::pair<uint32_t, uint32_t>>, bool> m_laneMemo;
	std::map<std::pair<std::pair<uint32_t, uint32_t>, std::pair<uint32_t, uint32_t>>, std::string> m_laneFailures;
	std::string m_lastFailure;
	std::vector<std::string> m_path;
	std::string m_difference;
	std::set<std::pair<uint32_t, uint32_t>> m_selectPairs;
	bool m_quiet = false;
};

uint32_t rootVariable(const Module &module, uint32_t pointer, std::vector<uint32_t> &chain)
{
	const Instruction *instruction = module.find(pointer);
	while (instruction != nullptr && (instruction->opcode == spv::OpAccessChain || instruction->opcode == spv::OpInBoundsAccessChain))
	{
		std::vector<uint32_t> indices;
		for (size_t index = 1; index < instruction->operands.size(); ++index)
		{
			const Instruction *constant = module.find(instruction->operands[index].words[0]);
			indices.push_back(constant != nullptr && constant->opcode == spv::OpConstant ? constant->operands[0].words[0] : 0xffffffffu);
		}
		chain.insert(chain.begin(), indices.begin(), indices.end());
		instruction = module.find(instruction->operands[0].words[0]);
	}
	return instruction != nullptr && instruction->opcode == spv::OpVariable ? instruction->result : 0;
}

struct Root
{
	std::string key;
	uint32_t value = 0;
};

std::optional<std::string> blockMemberKey(const Module &module, uint32_t variable, std::vector<uint32_t> &chain)
{
	const Instruction *declaration = module.find(variable);
	const Instruction *pointer = declaration != nullptr ? module.find(declaration->type) : nullptr;
	const Instruction *block = pointer != nullptr && pointer->opcode == spv::OpTypePointer ? module.find(pointer->operands[1].words[0]) : nullptr;
	if (block == nullptr || block->opcode != spv::OpTypeStruct || chain.empty())
		return std::nullopt;
	const auto members = module.memberDecorations.find(block->result);
	if (members == module.memberDecorations.end())
		return std::nullopt;
	for (const auto &decoration : members->second)
		if (decoration.size() > 2 && decoration[0] == chain.front() && decoration[1] == spv::DecorationBuiltIn)
		{
			chain.erase(chain.begin());
			return std::string(spv::BuiltInToString(static_cast<spv::BuiltIn>(decoration[2])));
		}
	return std::nullopt;
}

std::string variableKey(const Module &module, uint32_t variable)
{
	std::string key;
	const auto found = module.decorations.find(variable);
	if (found != module.decorations.end())
		for (const auto &decoration : found->second)
		{
			if (decoration.empty())
				continue;
			if (decoration[0] == spv::DecorationLocation && decoration.size() > 1)
				key += "location " + std::to_string(decoration[1]);
			else if (decoration[0] == spv::DecorationBuiltIn && decoration.size() > 1)
				key += std::string(spv::BuiltInToString(static_cast<spv::BuiltIn>(decoration[1])));
		}
	return key.empty() ? "output " + std::to_string(variable) : key;
}

std::map<std::string, std::vector<uint32_t>> rootsOf(const Module &module)
{
	std::map<std::string, std::vector<uint32_t>> roots;
	std::map<uint32_t, std::vector<std::pair<uint32_t, bool>>> branchesInto;
	for (const auto &instruction : module.instructions)
		if (instruction.opcode == spv::OpBranchConditional)
		{
			branchesInto[instruction.operands[1].words[0]].emplace_back(instruction.operands[0].words[0], true);
			branchesInto[instruction.operands[2].words[0]].emplace_back(instruction.operands[0].words[0], false);
		}
	for (const auto &instruction : module.instructions)
	{
		if (instruction.opcode == spv::OpStore)
		{
			std::vector<uint32_t> chain;
			const uint32_t variable = rootVariable(module, instruction.operands[0].words[0], chain);
			const Instruction *declaration = module.find(variable);
			if (declaration == nullptr || declaration->operands[0].words[0] != spv::StorageClassOutput)
				continue;
			std::string key = blockMemberKey(module, variable, chain).value_or(variableKey(module, variable));
			for (const uint32_t index : chain)
				key += "[" + (index == 0xffffffffu ? std::string("dynamic") : std::to_string(index)) + "]";
			roots[key].push_back(instruction.operands[1].words[0]);
		}
		else if (instruction.opcode == spv::OpKill || instruction.opcode == spv::OpTerminateInvocation)
		{
			const auto into = branchesInto.find(instruction.block);
			if (into == branchesInto.end())
			{
				roots["kill always"].push_back(0);
				continue;
			}
			for (const auto &[condition, taken] : into->second)
				roots[taken ? "kill when true" : "kill when false"].push_back(condition);
		}
	}
	return roots;
}
}

std::optional<std::vector<uint32_t>> canonicalShape(const std::vector<uint32_t> &words, std::string &error)
{
	spvtools::Optimizer optimizer(SPV_ENV_VULKAN_1_0);
	optimizer.SetMessageConsumer([&error](spv_message_level_t, const char *, const spv_position_t &, const char *message) {
		if (error.empty())
			error = message;
	});
	optimizer.RegisterPass(spvtools::CreateMergeReturnPass())
		.RegisterPass(spvtools::CreateInlineExhaustivePass())
		.RegisterPass(spvtools::CreateEliminateDeadFunctionsPass())
		.RegisterPass(spvtools::CreateLocalAccessChainConvertPass())
		.RegisterPass(spvtools::CreateLocalSingleBlockLoadStoreElimPass())
		.RegisterPass(spvtools::CreateLocalSingleStoreElimPass())
		.RegisterPass(spvtools::CreateSSARewritePass())
		.RegisterPass(spvtools::CreateAggressiveDCEPass())
		.RegisterPass(spvtools::CreateDeadVariableEliminationPass())
		.RegisterPass(spvtools::CreateLocalAccessChainConvertPass())
		.RegisterPass(spvtools::CreateSSARewritePass())
		.RegisterPass(spvtools::CreateAggressiveDCEPass())
		.RegisterPass(spvtools::CreateDeadVariableEliminationPass());
	std::vector<uint32_t> result;
	if (!optimizer.Run(words.data(), words.size(), &result))
	{
		if (error.empty())
			error = "optimizer refused the module";
		return std::nullopt;
	}
	return result;
}

std::optional<ShapeComparison> compareShapes(const std::vector<uint32_t> &own, const std::vector<uint32_t> &reference, std::string &error)
{
	const auto ownCanonical = canonicalShape(own, error);
	if (!ownCanonical)
	{
		error = "own: " + error;
		return std::nullopt;
	}
	const auto referenceCanonical = canonicalShape(reference, error);
	if (!referenceCanonical)
	{
		error = "glslang: " + error;
		return std::nullopt;
	}
	const auto ownModule = parseModule(*ownCanonical, error);
	const auto referenceModule = parseModule(*referenceCanonical, error);
	if (!ownModule || !referenceModule)
		return std::nullopt;
	const auto ownRoots = rootsOf(*ownModule);
	const auto referenceRoots = rootsOf(*referenceModule);
	ShapeComparison comparison;
	for (const auto &[key, values] : referenceRoots)
		if (ownRoots.find(key) == ownRoots.end())
		{
			comparison.difference = key + ": only glslang writes it";
			return comparison;
		}
	Comparer comparer(*ownModule, *referenceModule);
	for (const auto &[key, values] : ownRoots)
	{
		const auto found = referenceRoots.find(key);
		if (found == referenceRoots.end())
		{
			comparison.difference = key + ": only own writes it";
			return comparison;
		}
		if (values.size() != found->second.size())
		{
			comparison.difference = key + ": " + std::to_string(values.size()) + " vs " + std::to_string(found->second.size()) + " roots";
			return comparison;
		}
		for (size_t index = 0; index < values.size(); ++index)
		{
			if (values[index] == 0 && found->second[index] == 0)
				continue;
			if (!comparer.same(values[index], found->second[index]))
			{
				comparison.difference = key + (values.size() > 1 ? " #" + std::to_string(index) : "") + ": " + comparer.difference();
				return comparison;
			}
		}
	}
	comparison.equal = true;
	comparison.selectsAgainstBranches = comparer.selectsAgainstBranches();
	return comparison;
}
}
