#include "BuilderSample.h"

#include "RetailShader/HandWritten.h"
#include "RetailShader/SpirvBuilder.h"
#include "RetailShader/Translator.h"

namespace ShaderTrial
{

namespace
{

using namespace RetailShader::Spirv;

struct Types
{
	Id voidType, f, i, b, v2, v4, function;
};

Types types(Module &module)
{
	Types t;
	t.voidType = module.typeVoid();
	t.f = module.typeFloat();
	t.i = module.typeInt();
	t.b = module.typeBool();
	t.v2 = module.typeVector(t.f, 2);
	t.v4 = module.typeVector(t.f, 4);
	t.function = module.typeFunction(t.voidType, {});
	return t;
}

Id uniformBlock(Module &module, const Types &t, uint32_t registers, uint32_t binding)
{
	const Id array = module.typeArray(t.v4, registers);
	module.decorate(array, Decoration::ArrayStride, {16});
	const Id block = module.typeStruct({array});
	module.decorate(block, Decoration::Block);
	module.memberDecorate(block, 0, Decoration::Offset, {0});
	const Id variable = module.globalVariable(module.typePointer(StorageClass::Uniform, block), StorageClass::Uniform);
	module.decorate(variable, Decoration::DescriptorSet, {0});
	module.decorate(variable, Decoration::Binding, {binding});
	module.name(variable, "U");
	return variable;
}

Id loadRegister(Module &module, const Types &t, Id block, Id index)
{
	const Id pointer =
		module.op(Op::AccessChain, module.typePointer(StorageClass::Uniform, t.v4), {block, module.constantInt(0), index});
	return module.op(Op::Load, t.v4, {pointer});
}

Id output(Module &module, const Types &t, uint32_t location)
{
	const Id variable = module.globalVariable(module.typePointer(StorageClass::Output, t.v4), StorageClass::Output);
	module.decorate(variable, Decoration::Location, {location});
	return variable;
}

std::vector<uint32_t> vertexModule()
{
	Module module;
	module.capability(Capability::Shader);
	const Types t = types(module);
	const uint32_t registers = RetailShader::postQuadShiftRegister + 1;
	const Id block = uniformBlock(module, t, registers, RetailShader::glslVertexConstantBinding);
	const Id vertexIndex = module.globalVariable(module.typePointer(StorageClass::Input, t.i), StorageClass::Input);
	module.decorate(vertexIndex, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::VertexIndex)});
	const Id position = module.globalVariable(module.typePointer(StorageClass::Output, t.v4), StorageClass::Output);
	module.decorate(position, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::Position)});
	module.decorate(position, Decoration::Invariant);
	std::vector<Id> taps;
	for (uint32_t tap = 0; tap < RetailShader::postQuadTaps; ++tap)
		taps.push_back(output(module, t, RetailShader::varyingTexcoord + tap));
	const Id fog = output(module, t, RetailShader::varyingFog);

	const Id main = module.beginFunction(t.voidType, t.function);
	module.label();
	const Id index = module.op(Op::Load, t.i, {vertexIndex});
	const Id two = module.constantInt(2);
	const Id shifted = module.op(Op::ShiftLeftLogical, t.i, {index, module.constantInt(1)});
	const Id cornerX = module.op(Op::ConvertSToF, t.f, {module.op(Op::BitwiseAnd, t.i, {shifted, two})});
	const Id cornerY = module.op(Op::ConvertSToF, t.f, {module.op(Op::BitwiseAnd, t.i, {index, two})});
	const Id corner = module.op(Op::CompositeConstruct, t.v2, {cornerX, cornerY});
	const Id shift = loadRegister(module, t, block, module.constantInt(static_cast<int32_t>(RetailShader::postQuadShiftRegister)));
	const Id one = module.constantFloat(1.0f), zero = module.constantFloat(0.0f), twoF = module.constantFloat(2.0f);
	const Id x = module.op(Op::FSub, t.f,
		{module.op(Op::FSub, t.f, {module.op(Op::FMul, t.f, {cornerX, twoF}), one}),
			module.op(Op::CompositeExtract, t.f, {shift, 0})});
	const Id y = module.op(Op::FAdd, t.f,
		{module.op(Op::FSub, t.f, {one, module.op(Op::FMul, t.f, {cornerY, twoF})}),
			module.op(Op::CompositeExtract, t.f, {shift, 1})});
	module.opVoid(Op::Store, {position, module.op(Op::CompositeConstruct, t.v4, {x, y, zero, one})});
	for (uint32_t tap = 0; tap < RetailShader::postQuadTaps; ++tap)
	{
		const Id offset = loadRegister(module, t, block, module.constantInt(static_cast<int32_t>(tap)));
		const Id xy = module.op(Op::VectorShuffle, t.v2, {offset, offset, 0, 1});
		const Id sum = module.op(Op::FAdd, t.v2, {corner, xy});
		const Id value = module.op(Op::CompositeConstruct, t.v4,
			{module.op(Op::CompositeExtract, t.f, {sum, 0}), module.op(Op::CompositeExtract, t.f, {sum, 1}), zero, one});
		module.opVoid(Op::Store, {taps[tap], value});
	}
	module.opVoid(Op::Store, {fog, module.constantComposite(t.v4, {one, one, one, one})});
	module.opVoid(Op::Return);
	module.endFunction();

	std::vector<Id> interface{vertexIndex, position};
	interface.insert(interface.end(), taps.begin(), taps.end());
	interface.push_back(fog);
	module.entryPoint(ExecutionModel::Vertex, main, "main", interface);
	return module.words();
}

std::vector<uint32_t> pixelModule()
{
	Module module;
	module.capability(Capability::Shader);
	const Types t = types(module);
	const Id block = uniformBlock(module, t, builderSampleRegisters, RetailShader::glslPixelConstantBinding);
	const Id sampledType = module.typeSampledImage(Dim::Dim2D);
	const Id sampler = module.globalVariable(module.typePointer(StorageClass::UniformConstant, sampledType),
		StorageClass::UniformConstant);
	module.decorate(sampler, Decoration::DescriptorSet, {0});
	module.decorate(sampler, Decoration::Binding, {RetailShader::glslPixelTextureBinding});
	const Id texcoord = module.globalVariable(module.typePointer(StorageClass::Input, t.v4), StorageClass::Input);
	module.decorate(texcoord, Decoration::Location, {RetailShader::varyingTexcoord});
	const Id color = output(module, t, 0);
	const Id zero = module.constantFloat(0.0f), one = module.constantFloat(1.0f), four = module.constantFloat(4.0f);

	const Id mulType = module.typeFunction(t.f, {t.f, t.f});
	const Id mul = module.beginFunction(t.f, mulType);
	const Id a = module.parameter(t.f);
	const Id b = module.parameter(t.f);
	module.label();
	const Id either = module.op(Op::LogicalOr, t.b,
		{module.op(Op::FOrdEqual, t.b, {a, zero}), module.op(Op::FOrdEqual, t.b, {b, zero})});
	const Id product = module.op(Op::FMul, t.f, {a, b});
	module.opVoid(Op::ReturnValue, {module.op(Op::Select, t.f, {either, zero, product})});
	module.endFunction();
	module.name(mul, "d_mul1");

	const Id main = module.beginFunction(t.voidType, t.function);
	module.label();
	const Id accumulator = module.localVariable(module.typePointer(StorageClass::Function, t.v4));
	const Id counter = module.localVariable(module.typePointer(StorageClass::Function, t.i));
	const Id coordinates = module.op(Op::Load, t.v4, {texcoord});
	const Id uv = module.op(Op::VectorShuffle, t.v2, {coordinates, coordinates, 0, 1});
	const Id texel = module.op(Op::ImageSampleImplicitLod, t.v4, {module.op(Op::Load, sampledType, {sampler}), uv});
	module.opVoid(Op::Store, {accumulator, module.constantComposite(t.v4, {zero, zero, zero, zero})});
	module.opVoid(Op::Store, {counter, module.constantInt(0)});
	const Id header = module.newId(), check = module.newId(), body = module.newId(), next = module.newId(),
		merge = module.newId();
	module.opVoid(Op::Branch, {header});
	module.label(header);
	module.loopHeader(merge, next, check);
	module.label(check);
	const Id running = module.op(Op::SLessThan, t.b, {module.op(Op::Load, t.i, {counter}), module.constantInt(3)});
	module.opVoid(Op::BranchConditional, {running, body, merge});
	module.label(body);
	const Id constant = loadRegister(module, t, block, module.op(Op::Load, t.i, {counter}));
	module.opVoid(Op::Store,
		{accumulator, module.op(Op::FAdd, t.v4, {module.op(Op::Load, t.v4, {accumulator}), constant})});
	module.opVoid(Op::Branch, {next});
	module.label(next);
	module.opVoid(Op::Store,
		{counter, module.op(Op::IAdd, t.i, {module.op(Op::Load, t.i, {counter}), module.constantInt(1)})});
	module.opVoid(Op::Branch, {header});
	module.label(merge);

	const Id alpha = module.op(Op::CompositeExtract, t.f, {texel, 3});
	const Id reference = module.op(Op::CompositeExtract, t.f, {loadRegister(module, t, block, module.constantInt(3)), 0});
	const Id kill = module.newId(), keep = module.newId();
	const Id below = module.op(Op::FOrdLessThan, t.b, {alpha, reference});
	module.selection(below, kill, keep, keep);
	module.label(kill);
	module.opVoid(Op::Kill);
	module.label(keep);

	const Id sum = module.op(Op::Load, t.v4, {accumulator});
	const Id red = module.op(Op::FunctionCall, t.f,
		{mul, module.op(Op::CompositeExtract, t.f, {texel, 0}), module.op(Op::CompositeExtract, t.f, {sum, 0})});
	const Id green = module.ext(t.f, Glsl450::FClamp,
		{module.op(Op::FAdd, t.f, {module.op(Op::CompositeExtract, t.f, {texel, 1}), module.op(Op::CompositeExtract, t.f, {sum, 1})}),
			zero, one});
	const Id blue = module.op(Op::FDiv, t.f,
		{module.ext(t.f, Glsl450::Floor, {module.op(Op::FMul, t.f, {module.op(Op::CompositeExtract, t.f, {texel, 2}), four})}),
			four});
	module.opVoid(Op::Store, {color, module.op(Op::CompositeConstruct, t.v4, {red, green, blue, alpha})});
	module.opVoid(Op::Return);
	module.endFunction();

	module.entryPoint(ExecutionModel::Fragment, main, "main", {texcoord, color});
	module.executionMode(main, ExecutionMode::OriginUpperLeft);
	return module.words();
}

}

BuilderSample builderSample()
{
	BuilderSample sample;
	sample.vertex = vertexModule();
	sample.pixel = pixelModule();
	sample.pixelGlsl = "#version 450\n"
		"layout(std140, set = 0, binding = " + std::to_string(RetailShader::glslPixelConstantBinding) +
		") uniform Constants { vec4 c[" + std::to_string(builderSampleRegisters) + "]; } U;\n"
		"layout(set = 0, binding = " + std::to_string(RetailShader::glslPixelTextureBinding) + ") uniform sampler2D s0;\n"
		"layout(location = 0) in vec4 in_l0;\n"
		"layout(location = 0) out vec4 out_c0;\n"
		"float d_mul1(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }\n"
		"void main()\n{\n"
		"\tvec4 t = texture(s0, in_l0.xy);\n"
		"\tvec4 acc = vec4(0.0);\n"
		"\tfor (int i = 0; i < 3; ++i) acc += U.c[i];\n"
		"\tif (t.w < U.c[3].x) discard;\n"
		"\tout_c0 = vec4(d_mul1(t.x, acc.x), clamp(t.y + acc.y, 0.0, 1.0), floor(t.z * 4.0) / 4.0, t.w);\n"
		"}\n";
	return sample;
}

}
