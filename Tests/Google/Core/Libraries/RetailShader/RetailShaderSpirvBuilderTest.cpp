#include "RetailShader/SpirvBuilder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace
{

using namespace RetailShader::Spirv;

struct Instruction
{
	uint32_t opcode;
	std::vector<uint32_t> operands;
};

std::vector<Instruction> instructions(const std::vector<uint32_t> &words)
{
	std::vector<Instruction> result;
	for (size_t at = 5; at < words.size();)
	{
		const uint32_t count = words[at] >> 16;
		EXPECT_GT(count, 0u);
		if (count == 0)
			break;
		result.push_back({words[at] & 0xffffu, std::vector<uint32_t>(words.begin() + at + 1, words.begin() + at + count)});
		at += count;
	}
	return result;
}

size_t indexOf(const std::vector<Instruction> &list, Op opcode, size_t from = 0)
{
	for (size_t i = from; i < list.size(); ++i)
		if (list[i].opcode == static_cast<uint32_t>(opcode))
			return i;
	return list.size();
}

std::vector<uint32_t> minimalVertex(Module &module)
{
	module.capability(Capability::Shader);
	const Id float4 = module.typeVector(module.typeFloat(), 4);
	const Id position = module.globalVariable(module.typePointer(StorageClass::Output, float4), StorageClass::Output);
	module.decorate(position, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::Position)});
	const Id function = module.beginFunction(module.typeVoid(), module.typeFunction(module.typeVoid(), {}));
	module.label();
	const Id one = module.constantFloat(1.0f);
	const Id value = module.op(Op::CompositeConstruct, float4, {one, one, one, one});
	module.opVoid(Op::Store, {position, value});
	module.opVoid(Op::Return);
	module.endFunction();
	module.entryPoint(ExecutionModel::Vertex, function, "main", {position});
	return module.words();
}

TEST(RetailShaderSpirvBuilder, HeaderCarriesMagicVersionAndBound)
{
	Module module;
	const auto words = minimalVertex(module);
	ASSERT_GE(words.size(), 5u);
	EXPECT_EQ(words[0], 0x07230203u);
	EXPECT_EQ(words[1], 0x00010000u);
	EXPECT_EQ(words[3], module.newId());
	EXPECT_EQ(words[4], 0u);
}

TEST(RetailShaderSpirvBuilder, SectionsComeInTheLogicalLayoutOrder)
{
	Module module;
	const auto list = instructions(minimalVertex(module));
	const size_t capability = indexOf(list, Op::Capability);
	const size_t memory = indexOf(list, Op::MemoryModel);
	const size_t entry = indexOf(list, Op::EntryPoint);
	const size_t decorate = indexOf(list, Op::Decorate);
	const size_t type = indexOf(list, Op::TypeFloat);
	const size_t function = indexOf(list, Op::Function);
	ASSERT_LT(function, list.size());
	EXPECT_LT(capability, memory);
	EXPECT_LT(memory, entry);
	EXPECT_LT(entry, decorate);
	EXPECT_LT(decorate, type);
	EXPECT_LT(type, function);
	EXPECT_EQ(list.back().opcode, static_cast<uint32_t>(Op::FunctionEnd));
}

TEST(RetailShaderSpirvBuilder, TypesAndConstantsAreMadeOnce)
{
	Module module;
	const Id a = module.typeVector(module.typeFloat(), 4);
	const Id b = module.typeVector(module.typeFloat(), 4);
	EXPECT_EQ(a, b);
	EXPECT_NE(module.typeVector(module.typeFloat(), 3), a);
	EXPECT_EQ(module.constantFloat(0.5f), module.constantFloat(0.5f));
	EXPECT_NE(module.constantFloat(0.0f), module.constantFloat(-0.0f));
	EXPECT_NE(module.constantInt(1), module.constantUint(1));
	EXPECT_EQ(module.typeSampledImage(Dim::Cube), module.typeSampledImage(Dim::Cube));
	EXPECT_NE(module.typeSampledImage(Dim::Cube), module.typeSampledImage(Dim::Dim2D));
	EXPECT_NE(module.typeStruct({a}), module.typeStruct({a}));
}

TEST(RetailShaderSpirvBuilder, LocalVariablesOpenTheFirstBlock)
{
	Module module;
	module.capability(Capability::Shader);
	const Id float4 = module.typeVector(module.typeFloat(), 4);
	const Id pointer = module.typePointer(StorageClass::Function, float4);
	module.beginFunction(module.typeVoid(), module.typeFunction(module.typeVoid(), {}));
	module.label();
	const Id zero = module.constantComposite(float4, {module.constantFloat(0.0f), module.constantFloat(0.0f),
		module.constantFloat(0.0f), module.constantFloat(0.0f)});
	const Id first = module.localVariable(pointer);
	module.opVoid(Op::Store, {first, zero});
	const Id second = module.localVariable(pointer);
	module.opVoid(Op::Store, {second, zero});
	module.opVoid(Op::Return);
	module.endFunction();
	const auto list = instructions(module.words());
	const size_t label = indexOf(list, Op::Label);
	ASSERT_LT(label + 3, list.size());
	EXPECT_EQ(list[label + 1].opcode, static_cast<uint32_t>(Op::Variable));
	EXPECT_EQ(list[label + 1].operands[1], first);
	EXPECT_EQ(list[label + 2].opcode, static_cast<uint32_t>(Op::Variable));
	EXPECT_EQ(list[label + 2].operands[1], second);
	EXPECT_EQ(list[label + 3].opcode, static_cast<uint32_t>(Op::Store));
}

TEST(RetailShaderSpirvBuilder, ExtendedInstructionsImportTheSetOnce)
{
	Module module;
	module.capability(Capability::Shader);
	module.capability(Capability::Shader);
	const Id f = module.typeFloat();
	module.beginFunction(module.typeVoid(), module.typeFunction(module.typeVoid(), {}));
	module.label();
	module.ext(f, Glsl450::Floor, {module.constantFloat(1.5f)});
	module.ext(f, Glsl450::Exp2, {module.constantFloat(1.5f)});
	module.opVoid(Op::Return);
	module.endFunction();
	const auto list = instructions(module.words());
	size_t imports = 0, capabilities = 0;
	for (const auto &instruction : list)
	{
		imports += instruction.opcode == static_cast<uint32_t>(Op::ExtInstImport);
		capabilities += instruction.opcode == static_cast<uint32_t>(Op::Capability);
	}
	EXPECT_EQ(imports, 1u);
	EXPECT_EQ(capabilities, 1u);
	const auto &import = list[indexOf(list, Op::ExtInstImport)];
	EXPECT_EQ(import.operands.size(), 5u);
	EXPECT_EQ(import.operands[1], uint32_t('G') | uint32_t('L') << 8 | uint32_t('S') << 16 | uint32_t('L') << 24);
	EXPECT_EQ(import.operands[4], 0u);
	const auto &floor = list[indexOf(list, Op::ExtInst)];
	EXPECT_EQ(floor.operands[2], import.operands[0]);
	EXPECT_EQ(floor.operands[3], static_cast<uint32_t>(Glsl450::Floor));
}

TEST(RetailShaderSpirvBuilder, TerminatorsCloseTheBlock)
{
	Module module;
	module.beginFunction(module.typeVoid(), module.typeFunction(module.typeVoid(), {}));
	module.label();
	EXPECT_TRUE(module.blockOpen());
	const Id next = module.newId();
	module.opVoid(Op::Branch, {next});
	EXPECT_FALSE(module.blockOpen());
	EXPECT_THROW(module.op(Op::FAdd, module.typeFloat(), {}), std::runtime_error);
	module.label(next);
	EXPECT_TRUE(module.blockOpen());
	EXPECT_THROW(module.endFunction(), std::runtime_error);
	module.opVoid(Op::Return);
	module.endFunction();
	const auto list = instructions(module.words());
	const size_t branch = indexOf(list, Op::Branch);
	ASSERT_LT(branch + 1, list.size());
	EXPECT_EQ(list[branch].operands[0], next);
	EXPECT_EQ(list[branch + 1].opcode, static_cast<uint32_t>(Op::Label));
	EXPECT_EQ(list[branch + 1].operands[0], next);
}

TEST(RetailShaderSpirvBuilder, MisuseIsRefused)
{
	Module module;
	EXPECT_THROW(module.label(), std::runtime_error);
	EXPECT_THROW(module.localVariable(module.typePointer(StorageClass::Function, module.typeFloat())), std::runtime_error);
	EXPECT_THROW(module.globalVariable(module.typePointer(StorageClass::Function, module.typeFloat()), StorageClass::Function),
		std::runtime_error);
	module.beginFunction(module.typeVoid(), module.typeFunction(module.typeVoid(), {}));
	EXPECT_THROW(module.words(), std::runtime_error);
	EXPECT_THROW(module.beginFunction(module.typeVoid(), module.typeFunction(module.typeVoid(), {})), std::runtime_error);
}

TEST(RetailShaderSpirvBuilder, ConstantsPutTheTypeBeforeTheResult)
{
	Module module;
	const Id f = module.typeFloat();
	const Id half = module.constantFloat(0.5f);
	const Id truth = module.constantBool(true);
	const Id pair = module.constantComposite(module.typeVector(f, 2), {half, half});
	module.capability(Capability::Shader);
	const auto list = instructions(module.words());
	const auto &constant = list[indexOf(list, Op::Constant)];
	ASSERT_EQ(constant.operands.size(), 3u);
	EXPECT_EQ(constant.operands[0], f);
	EXPECT_EQ(constant.operands[1], half);
	EXPECT_EQ(constant.operands[2], 0x3f000000u);
	const auto &boolean = list[indexOf(list, Op::ConstantTrue)];
	EXPECT_EQ(boolean.operands[0], module.typeBool());
	EXPECT_EQ(boolean.operands[1], truth);
	const auto &composite = list[indexOf(list, Op::ConstantComposite)];
	EXPECT_EQ(composite.operands[0], module.typeVector(f, 2));
	EXPECT_EQ(composite.operands[1], pair);
	EXPECT_EQ(composite.operands[2], half);
}

TEST(RetailShaderSpirvBuilder, ResultIdsAreDefinedOnce)
{
	Module module;
	const auto list = instructions(minimalVertex(module));
	const uint32_t resultFirst[] = {static_cast<uint32_t>(Op::TypeVoid), static_cast<uint32_t>(Op::TypeFloat),
		static_cast<uint32_t>(Op::TypeVector), static_cast<uint32_t>(Op::TypePointer), static_cast<uint32_t>(Op::TypeFunction),
		static_cast<uint32_t>(Op::Label)};
	const uint32_t typeFirst[] = {static_cast<uint32_t>(Op::Constant), static_cast<uint32_t>(Op::Variable),
		static_cast<uint32_t>(Op::Function), static_cast<uint32_t>(Op::CompositeConstruct)};
	std::vector<uint32_t> defined;
	for (const auto &instruction : list)
	{
		for (const uint32_t opcode : resultFirst)
			if (instruction.opcode == opcode)
				defined.push_back(instruction.operands[0]);
		for (const uint32_t opcode : typeFirst)
			if (instruction.opcode == opcode)
				defined.push_back(instruction.operands[1]);
	}
	std::sort(defined.begin(), defined.end());
	EXPECT_EQ(std::adjacent_find(defined.begin(), defined.end()), defined.end());
	EXPECT_EQ(defined.size(), 10u);
}

TEST(RetailShaderSpirvBuilder, MergeInstructionsSitRightBeforeTheirBranch)
{
	Module module;
	module.beginFunction(module.typeVoid(), module.typeFunction(module.typeVoid(), {}));
	module.label();
	const Id header = module.newId(), body = module.newId(), next = module.newId(), merge = module.newId(),
		after = module.newId();
	module.opVoid(Op::Branch, {header});
	module.label(header);
	module.loopHeader(merge, next, body);
	module.label(body);
	module.opVoid(Op::Branch, {next});
	module.label(next);
	module.opVoid(Op::Branch, {header});
	module.label(merge);
	module.selection(module.constantBool(true), after, after, after);
	module.label(after);
	module.opVoid(Op::Return);
	module.endFunction();
	const auto list = instructions(module.words());
	const size_t loop = indexOf(list, Op::LoopMerge);
	ASSERT_LT(loop + 1, list.size());
	EXPECT_EQ(list[loop + 1].opcode, static_cast<uint32_t>(Op::Branch));
	EXPECT_EQ(list[loop + 1].operands[0], body);
	EXPECT_EQ(list[loop].operands, (std::vector<uint32_t>{merge, next, 0}));
	const size_t selection = indexOf(list, Op::SelectionMerge);
	ASSERT_LT(selection + 1, list.size());
	EXPECT_EQ(list[selection + 1].opcode, static_cast<uint32_t>(Op::BranchConditional));
}

}
