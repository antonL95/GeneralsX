#include <gtest/gtest.h>

#include <cstring>

#include "RetailShader/PackRegisters.h"
#include "WW3D2/retailfxprogram.h"

TEST(PackRegisters, MatchesTheLayoutOfAConstantsBlock)
{
	RetailShader::UniformLayout layout;
	layout.floatRegisters = 3;
	layout.intRegisters = 2;
	RetailFX::Registers registers;
	for (unsigned reg = 0; reg < 6; ++reg)
		registers.floats[reg] = {float(reg), float(reg) + 0.25f, float(reg) + 0.5f, float(reg) + 0.75f};
	registers.booleans[0] = 1;
	registers.booleans[3] = 7;
	RetailShader::FixedState fixed;
	fixed.fog[2] = 5.0f;
	std::vector<std::uint8_t> bytes(5, 9);
	RetailShader::packRegistersInto(layout, reinterpret_cast<const float (*)[4]>(registers.floats.data()),
		registers.booleans.data(), fixed, bytes);

	std::vector<std::uint8_t> expected(layout.bytes(), 0);
	std::memcpy(expected.data(), registers.floats.data(), 3 * 16);
	const std::uint32_t mask = 0b1001;
	std::memcpy(expected.data() + layout.boolOffset(), &mask, sizeof(mask));
	std::memcpy(expected.data() + layout.fixedOffset(), &fixed, sizeof(fixed));
	EXPECT_EQ(bytes, expected);
}

TEST(PackRegisters, ClearsEverythingARegisterFillCouldHaveWritten)
{
	RetailFX::Registers registers;
	registers.floats[0] = {1, 2, 3, 4};
	registers.floats[9] = {5, 6, 7, 8};
	registers.floats[10] = {9, 9, 9, 9};
	registers.booleans[2] = 1;
	RetailFX::clearRegisters(registers, 10);
	EXPECT_EQ(registers.floats[0], (RetailFX::Register{}));
	EXPECT_EQ(registers.floats[9], (RetailFX::Register{}));
	EXPECT_EQ(registers.floats[10], (RetailFX::Register{9, 9, 9, 9}));
	EXPECT_EQ(registers.booleans[2], 0);
}

TEST(PackRegisters, GuardClearsOnScopeExit)
{
	RetailFX::Registers registers;
	{
		const RetailFX::ClearedRegisters guard(registers, 4);
		registers.floats[3] = {1, 1, 1, 1};
	}
	EXPECT_EQ(registers.floats[3], (RetailFX::Register{}));
}

TEST(PackRegisters, PlanExtentCoversBindingsAndPreshaderOutputs)
{
	RetailFX::Program program;
	RetailFX::Binding binding;
	binding.bank = 2;
	binding.first = 10;
	binding.count = 4;
	program.bindings.push_back(binding);
	RetailFX::Binding booleanBinding;
	booleanBinding.bank = 0;
	booleanBinding.first = 200;
	booleanBinding.count = 1;
	program.bindings.push_back(booleanBinding);
	RetailFX::Binding input;
	input.bank = 2;
	input.first = 2;
	input.count = 3;
	program.inputs.push_back(input);
	RetailFX::Instruction instruction{};
	instruction.operation = 0x204;
	instruction.components = 4;
	instruction.output = {4, 80};
	program.instructions.push_back(instruction);
	const RetailFX::ParamPlan plan = RetailFX::planFor(program);
	EXPECT_EQ(plan.registerExtent, 21u);
	EXPECT_EQ(plan.inputExtent, 5u);
}

TEST(PackRegisters, ConstantsResetEqualsAFreshBlock)
{
	static RetailShader::Constants used;
	used.c[200][3] = 4.0f;
	used.i[5][1] = 9;
	used.setBool(3, true);
	used.fixed.fog[1] = 2.0f;
	used.fixed.bumpMatrix[1][2] = 3.0f;
	used.reset();
	static const RetailShader::Constants fresh;
	EXPECT_EQ(std::memcmp(&used, &fresh, sizeof(fresh)), 0);
}
