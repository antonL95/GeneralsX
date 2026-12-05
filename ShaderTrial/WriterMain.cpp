#include "Capture.h"
#include "DumpPrograms.h"
#include "FixedSynthetic.h"
#include "ProbePatch.h"
#include "SpirvReflect.h"
#include "MslContraction.h"
#include "SpirvShape.h"
#include "WriterDraw.h"

#include "RetailShader/Bytecode.h"
#include "RetailShader/FixedDraw.h"
#include "RetailShader/HandWritten.h"
#include "RetailShader/Msl.h"
#include "RetailShader/Spirv.h"

#include <spirv-tools/libspirv.hpp>

#include <cinttypes>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{

enum class Mode
{
	Own,
	Twin,
	Negative,
	Mutate,
	Ulp,
	Digest,
	Shape,
	ShapeMutate,
	Contraction
};

using TranslateFunction = std::function<std::optional<RetailShader::Translation>(const RetailShader::Options &, std::string &)>;

struct Work
{
	std::string hash;
	std::string model;
	std::string name;
	bool clip = false;
	bool clipVariant = true;
	TranslateFunction translate;
};

std::optional<RetailShader::Translation> withSpirv(std::optional<RetailShader::Translation> translation, std::string &error)
{
	if (translation && !RetailShader::finishWithSpirv(*translation, translation->shaderInterface.pixel, error))
		return std::nullopt;
	return translation;
}

std::string keyText(uint64_t hash)
{
	char buffer[20];
	std::snprintf(buffer, sizeof(buffer), "%016" PRIx64, hash);
	return buffer;
}

void addFixed(std::vector<Work> &work, const RetailShader::FixedDrawState &state, bool pixelFixed, const std::string &name)
{
	std::string error;
	const auto vertexKey = RetailShader::fixedVertexKey(state, pixelFixed, error);
	if (vertexKey)
	{
		const bool screen = vertexKey->position == RetailShader::PositionKind::Screen;
		for (const bool clip : {false, true})
		{
			if (clip && screen)
				continue;
			Work item{keyText(RetailShader::fixedKeyHash(*vertexKey)), clip ? "ff-vs+clip" : "ff-vs", name, clip, !screen, {}};
			const auto key = *vertexKey;
			item.translate = [key](const RetailShader::Options &options, std::string &failure) {
				auto variant = key;
				variant.clipPlanes = options.clipPlanes;
				return withSpirv(RetailShader::fixedVertexShader(variant, failure, options), failure);
			};
			work.push_back(std::move(item));
		}
	}
	else
		std::printf("fixed-key\t%s\tvertex\t%s\n", name.c_str(), error.c_str());
	if (!pixelFixed)
		return;
	const auto pixelKey = RetailShader::fixedPixelKey(state, error);
	if (!pixelKey)
	{
		std::printf("fixed-key\t%s\tpixel\t%s\n", name.c_str(), error.c_str());
		return;
	}
	Work item{keyText(RetailShader::fixedKeyHash(*pixelKey)), "ff-ps", name, false, false, {}};
	const auto key = *pixelKey;
	item.translate = [key](const RetailShader::Options &options, std::string &failure) {
		return withSpirv(RetailShader::fixedPixelShader(key, failure, options), failure);
	};
	work.push_back(std::move(item));
}

void addProgram(std::vector<Work> &work, const std::vector<uint32_t> &tokens, const std::string &name)
{
	std::string error;
	const auto shader = RetailShader::decode(tokens, error);
	if (!shader)
		return;
	for (const bool clip : {false, true})
	{
		if (clip && shader->pixel)
			continue;
		const std::string model = std::string(shader->pixel ? "ps_" : "vs_") + std::to_string(shader->major) + "_" +
			std::to_string(shader->minor) + (clip ? "+clip" : "");
		work.push_back({keyText(RetailShader::bytecodeHash(tokens)), model, name, clip, !shader->pixel,
			[tokens](const RetailShader::Options &options, std::string &failure) {
				return RetailShader::translateToSpirv(tokens, options, failure);
			}});
	}
}

std::vector<Work> collectWork(const std::filesystem::path &dump)
{
	std::vector<Work> work;
	for (const auto &file : ShaderTrial::dumpFiles(dump.string()))
		for (const auto &program : ShaderTrial::programsOf(file))
			addProgram(work, program.tokens, program.name);
	std::vector<std::filesystem::path> captures;
	const auto folder = dump.parent_path();
	if (std::filesystem::is_directory(folder))
		for (const auto &entry : std::filesystem::directory_iterator(folder))
			if (entry.is_regular_file() && ShaderTrial::isFixedCapture(entry.path().string()))
				captures.push_back(entry.path());
	std::sort(captures.begin(), captures.end());
	for (const auto &path : captures)
	{
		std::string error;
		const auto capture = ShaderTrial::readFixedCapture(path.string(), error);
		const std::string name = path.filename().string();
		if (!capture)
		{
			std::printf("fixed-capture\t%s\t%s\n", name.c_str(), error.c_str());
			continue;
		}
		addFixed(work, capture->state, capture->ps.empty(), name);
		if (!capture->ps.empty())
			addProgram(work, capture->ps, "capture:" + name);
		if (const auto plain = ShaderTrial::withoutLeftoverTransforms(capture->state))
			addFixed(work, *plain, capture->ps.empty(), "synthetic:" + name + "-plain-texcoords");
	}
	for (const auto &draw : ShaderTrial::syntheticFixedDraws())
		addFixed(work, draw.state, true, draw.name);
	return work;
}

std::optional<std::string> swapSelects(std::vector<uint32_t> &words)
{
	unsigned swapped = 0;
	for (size_t index = 5; index < words.size();)
	{
		const uint32_t count = words[index] >> 16;
		if (count == 0)
			return std::nullopt;
		if ((words[index] & 0xffffu) == 169u && count == 6 && words[index + 4] != words[index + 5])
		{
			std::swap(words[index + 4], words[index + 5]);
			++swapped;
		}
		index += count;
	}
	if (swapped == 0)
		return std::nullopt;
	return std::to_string(swapped) + " selects with arms swapped";
}

struct Tally
{
	unsigned programs = 0;
	unsigned own = 0;
	unsigned valid = 0;
	unsigned interface = 0;
	unsigned pixels = 0;
};

std::string firstLine(const std::string &text)
{
	return text.substr(0, std::min(text.find('\n'), size_t(200)));
}

std::string hashText(const std::vector<uint32_t> &tokens)
{
	return keyText(RetailShader::bytecodeHash(tokens));
}

bool validate(const std::vector<uint32_t> &words, std::string &message)
{
	for (const auto environment : {SPV_ENV_VULKAN_1_0, SPV_ENV_VULKAN_1_3})
	{
		spvtools::SpirvTools tools(environment);
		std::string first;
		tools.SetMessageConsumer([&](spv_message_level_t, const char *, const spv_position_t &, const char *text) {
			if (first.empty())
				first = text;
		});
		if (!tools.Validate(words))
		{
			message = std::string(environment == SPV_ENV_VULKAN_1_0 ? "vulkan1.0: " : "vulkan1.3: ") + first;
			return false;
		}
	}
	return true;
}

std::string firstDifference(const std::string &a, const std::string &b)
{
	size_t start = 0;
	while (true)
	{
		const size_t endA = a.find('\n', start), endB = b.find('\n', start);
		const std::string lineA = a.substr(start, endA - start), lineB = b.substr(start, endB - start);
		if (lineA != lineB)
			return "own: " + lineA + " | glslang: " + lineB;
		if (endA == std::string::npos || endB == std::string::npos)
			return "length differs";
		start = endA + 1;
	}
}

}

constexpr unsigned mutationAttempts = 8;

int main(int argc, char **argv)
{
	if (argc >= 4 && argc <= 5 && std::string(argv[2]) == "show")
	{
		const std::string what = argc == 5 ? argv[4] : "glsl";
		for (const auto &file : ShaderTrial::dumpFiles(argv[1]))
			for (const auto &program : ShaderTrial::programsOf(file))
				if (hashText(program.tokens) == argv[3])
				{
					std::string error;
					RetailShader::Options options;
					options.spirvWriter = RetailShader::SpirvWriter::Glslang;
					options.clipPlanes = what.find("clip") != std::string::npos;
					if (what.find("own") != std::string::npos)
						options.spirvWriter = RetailShader::SpirvWriter::Own;
					if (what == "glsl")
					{
						const auto translation = RetailShader::translate(program.tokens, options, error);
						std::printf("%s\n%s\n", program.name.c_str(), translation ? translation->text.c_str() : error.c_str());
						return translation ? 0 : 1;
					}
					const auto translation = RetailShader::translateToSpirv(program.tokens, options, error);
					if (!translation)
					{
						std::printf("%s\n", error.c_str());
						return 1;
					}
					if (what.find("msl") != std::string::npos)
					{
						uint32_t slots = 0;
						for (const auto &texture : translation->shaderInterface.textures)
							slots |= 1u << texture.slot;
						const auto msl = RetailShader::mslFromSpirv(translation->spirv,
							RetailShader::mslContract(translation->shaderInterface.pixel, slots), error);
						std::printf("%s\n%s\n", program.name.c_str(), msl ? msl->text.c_str() : error.c_str());
						return msl ? 0 : 1;
					}
					spvtools::SpirvTools tools(SPV_ENV_VULKAN_1_0);
					std::string text;
					tools.Disassemble(translation->spirv, &text,
						SPV_BINARY_TO_TEXT_OPTION_FRIENDLY_NAMES | SPV_BINARY_TO_TEXT_OPTION_INDENT);
					std::printf("%s\n%s\n", program.name.c_str(), text.c_str());
					return 0;
				}
		std::fprintf(stderr, "no program with hash %s\n", argv[3]);
		return 1;
	}
	if (argc >= 4 && argc <= 5 && std::string(argv[2]) == "show-fixed")
	{
		const std::string what = argc == 5 ? argv[4] : "glsl";
		for (const auto &item : collectWork(argv[1]))
		{
			if (item.hash != argv[3] || item.clip != (what.find("clip") != std::string::npos))
				continue;
			RetailShader::Options options;
			options.spirvWriter = RetailShader::SpirvWriter::Glslang;
			options.clipPlanes = item.clip;
			if (what.find("own") != std::string::npos)
				options.spirvWriter = RetailShader::SpirvWriter::Own;
			std::string error;
			const auto translation = item.translate(options, error);
			if (!translation)
			{
				std::printf("%s\n", error.c_str());
				return 1;
			}
			if (what.rfind("glsl", 0) == 0)
			{
				std::printf("%s %s\n%s\n", item.model.c_str(), item.name.c_str(), translation->text.c_str());
				return 0;
			}
			if (what.find("msl") != std::string::npos)
			{
				const auto msl = RetailShader::mslFromSpirv(translation->spirv, RetailShader::mslContract(translation->shaderInterface), error);
				std::printf("%s %s\n%s\n", item.model.c_str(), item.name.c_str(), msl ? msl->text.c_str() : error.c_str());
				return msl ? 0 : 1;
			}
			auto words = translation->spirv;
			if (what.find("shape") != std::string::npos)
			{
				const auto canonical = ShaderTrial::canonicalShape(words, error);
				if (!canonical)
				{
					std::printf("%s\n", error.c_str());
					return 1;
				}
				words = *canonical;
			}
			spvtools::SpirvTools tools(SPV_ENV_VULKAN_1_0);
			std::string text;
			tools.Disassemble(words, &text, SPV_BINARY_TO_TEXT_OPTION_FRIENDLY_NAMES | SPV_BINARY_TO_TEXT_OPTION_INDENT);
			std::printf("%s %s\n%s\n", item.model.c_str(), item.name.c_str(), text.c_str());
			return 0;
		}
		std::fprintf(stderr, "no fixed function key with hash %s\n", argv[3]);
		return 1;
	}
	if (argc < 2 || argc > 3)
	{
		std::fprintf(stderr, "usage: retail_shader_writer <dump folder> [own|twin|negative|mutate|ulp|own-mutate|own-ulp|own-digest|shape|shape-mutate|shape-ulp|shape-swap|contraction|contraction-split]\n"
			"       retail_shader_writer <dump folder> show <program hash> [glsl|spirv|spirv-clip|own|own-clip|msl|own-msl]\n"
			"       retail_shader_writer <dump folder> show-fixed <key hash> [glsl|glsl-clip|spirv|spirv-clip|own|own-clip|msl|own-msl|shape|shape-clip|own-shape|own-shape-clip]\n");
		return 2;
	}
	Mode mode = Mode::Own;
	bool ownCandidate = true;
	bool shapeUlp = false;
	bool shapeSwap = false;
	bool contractionSplit = false;
	if (argc == 3)
	{
		const std::string name = argv[2];
		if (name == "twin")
			mode = Mode::Twin;
		else if (name == "negative")
			mode = Mode::Negative;
		else if (name == "mutate" || name == "own-mutate")
			mode = Mode::Mutate;
		else if (name == "ulp" || name == "own-ulp")
			mode = Mode::Ulp;
		else if (name == "own-digest")
			mode = Mode::Digest;
		else if (name == "shape")
			mode = Mode::Shape;
		else if (name == "contraction" || name == "contraction-split")
			mode = Mode::Contraction;
		else if (name == "shape-mutate" || name == "shape-ulp" || name == "shape-swap")
			mode = Mode::ShapeMutate;
		else if (name != "own")
		{
			std::fprintf(stderr, "unknown mode %s\n", argv[2]);
			return 2;
		}
		ownCandidate = name.rfind("own", 0) == 0 || mode == Mode::Shape || mode == Mode::ShapeMutate || mode == Mode::Contraction;
		shapeUlp = name == "shape-ulp";
		shapeSwap = name == "shape-swap";
		contractionSplit = name == "contraction-split";
	}
	ShaderTrial::WriterDraw drawer;
	std::string openError;
	if (mode != Mode::Digest && mode != Mode::Shape && mode != Mode::ShapeMutate && mode != Mode::Contraction && !drawer.open(openError))
	{
		std::fprintf(stderr, "device: %s\n", openError.c_str());
		return 2;
	}
	unsigned draws = 0, kept = 0, unmutable = 0, undetected = 0, vacuous = 0;
	std::map<std::string, Tally> tallies;
	std::map<std::string, unsigned> unsupported;
	unsigned mismatches = 0, shapeEqual = 0, shapeBranches = 0, shapeDiffer = 0;
	std::set<std::string> seen;
	for (const auto &item : collectWork(argv[1]))
	{
		const std::string &hash = item.hash, &model = item.model;
		const bool clip = item.clip;
		if (!seen.insert(hash + model).second)
			continue;
		auto &tally = tallies[model];
		++tally.programs;
		RetailShader::Options reference;
		reference.spirvWriter = RetailShader::SpirvWriter::Glslang;
		reference.clipPlanes = clip;
		std::string referenceError;
		const auto glslang = item.translate(reference, referenceError);
		if (!glslang)
		{
			std::printf("mismatch\t%s\t%s\t%s\tglslang\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(),
				firstLine(referenceError).c_str());
			++mismatches;
			continue;
		}
		RetailShader::Options candidate = reference;
		if (ownCandidate)
			candidate.spirvWriter = RetailShader::SpirvWriter::Own;
		else if (mode == Mode::Negative)
		{
			if (!item.clipVariant)
				continue;
			candidate.clipPlanes = !clip;
		}
		std::string candidateError;
		auto own = item.translate(candidate, candidateError);
		if (!own)
		{
			++unsupported[model + "\t" + firstLine(candidateError)];
			continue;
		}
		if (mode == Mode::Digest)
		{
			std::printf("digest\t%s\t%s\t%s\n", hash.c_str(), model.c_str(), keyText(RetailShader::glslTextHash(
				std::string_view(reinterpret_cast<const char *>(own->spirv.data()), own->spirv.size() * 4))).c_str());
			++tally.own;
			continue;
		}
		if (mode == Mode::Contraction)
		{
			++tally.own;
			std::string mslError;
			const auto ownMsl = RetailShader::mslFromSpirv(own->spirv, RetailShader::mslContract(own->shaderInterface), mslError);
			const auto glslangMsl = ownMsl ? RetailShader::mslFromSpirv(glslang->spirv, RetailShader::mslContract(glslang->shaderInterface), mslError) : std::nullopt;
			std::optional<std::string> ownText;
			if (ownMsl && glslangMsl)
				ownText = contractionSplit ? ShaderTrial::splitFirstFusedProduct(ownMsl->text, mslError) : std::optional<std::string>(ownMsl->text);
			if (contractionSplit && ownMsl && glslangMsl && !ownText && mslError.empty())
			{
				++unmutable;
				continue;
			}
			const auto comparison = ownText ? ShaderTrial::compareContraction(*ownText, glslangMsl->text, mslError) : std::nullopt;
			if (!comparison)
			{
				std::printf("mismatch\t%s\t%s\t%s\tcontraction\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(), firstLine(mslError).c_str());
				++mismatches;
				continue;
			}
			const bool same = comparison->differences.empty() && comparison->unmatched.empty();
			if (contractionSplit)
			{
				if (comparison->differences.empty() || !comparison->unmatched.empty())
				{
					std::printf("blind\t%s\t%s\t%s\tsplit product not reported\n", hash.c_str(), model.c_str(), item.name.c_str());
					++undetected;
				}
				continue;
			}
			std::printf("contraction\t%s\t%s\t%s\t%s\tfused=%u\tsplit=%u\tonly-own=%u\tonly-glslang=%u\tdiffer=%zu\n", hash.c_str(), model.c_str(),
				item.name.c_str(), same ? "same" : "differs", comparison->fusedBoth, comparison->splitBoth, comparison->onlyOwn,
				comparison->onlyReference, comparison->differences.size());
			for (const auto &line : comparison->differences)
				std::printf("contraction-difference\t%s\t%s\t%s\n", hash.c_str(), model.c_str(), line.c_str());
			for (const auto &line : comparison->unmatched)
				std::printf("contraction-unmatched\t%s\t%s\t%s\n", hash.c_str(), model.c_str(), line.c_str());
			same ? ++shapeEqual : ++shapeDiffer;
			continue;
		}
		if (mode == Mode::ShapeMutate)
		{
			++tally.own;
			const auto change = shapeSwap ? swapSelects(own->spirv) : ShaderTrial::mutateArithmetic(own->spirv, shapeUlp);
			if (!change)
			{
				++unmutable;
				continue;
			}
			std::string shapeError;
			const auto shape = ShaderTrial::compareShapes(own->spirv, glslang->spirv, shapeError);
			if (shape && shape->equal)
			{
				std::printf("blind\t%s\t%s\t%s\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(), change->c_str());
				++undetected;
			}
			else
				++tally.pixels;
			continue;
		}
		if (mode == Mode::Shape)
		{
			++tally.own;
			std::string shapeError;
			const auto shape = ShaderTrial::compareShapes(own->spirv, glslang->spirv, shapeError);
			if (!shape)
			{
				std::printf("mismatch\t%s\t%s\t%s\tshape\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(),
					firstLine(shapeError).c_str());
				++mismatches;
				continue;
			}
			const bool branches = shape->selectsAgainstBranches != 0;
			std::printf("shape\t%s\t%s\t%s\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(),
				!shape->equal ? ("differs\t" + shape->difference).c_str()
				: branches ? ("equal-apart-from-branches\t" + std::to_string(shape->selectsAgainstBranches) + " selects against branches").c_str()
				: "equal");
			if (shape->equal && !branches)
			{
				++tally.pixels;
				++shapeEqual;
			}
			else if (shape->equal)
				++shapeBranches;
			else
				++shapeDiffer;
			continue;
		}
		std::string mutation;
		const auto pristine = own->spirv;
		if (mode == Mode::Mutate || mode == Mode::Ulp)
		{
			const auto done = ShaderTrial::mutateArithmetic(own->spirv, mode == Mode::Ulp);
			if (!done)
			{
				++unmutable;
				std::printf("unmutable\t%s\t%s\t%s\n", hash.c_str(), model.c_str(), item.name.c_str());
				continue;
			}
			mutation = *done;
		}
		++tally.own;
		std::string message;
		if (!validate(own->spirv, message))
		{
			std::printf("mismatch\t%s\t%s\t%s\tspirv-val\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(),
				message.c_str());
			++mismatches;
			continue;
		}
		++tally.valid;
		const auto ownInterface = ShaderTrial::describeInterface(own->spirv, message);
		std::string referenceMessage;
		const auto referenceInterface = ShaderTrial::describeInterface(glslang->spirv, referenceMessage);
		if (!ownInterface || !referenceInterface)
		{
			std::printf("mismatch\t%s\t%s\t%s\treflect\t%s%s\n", hash.c_str(), model.c_str(), item.name.c_str(),
				message.c_str(), referenceMessage.c_str());
			++mismatches;
			continue;
		}
		if (*ownInterface != *referenceInterface)
		{
			std::printf("mismatch\t%s\t%s\t%s\tinterface\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(),
				firstDifference(*ownInterface, *referenceInterface).c_str());
			++mismatches;
			continue;
		}
		++tally.interface;
		ShaderTrial::DrawResult drawn;
		std::string drawError;
		if (!drawer.compare(*glslang, own->spirv, drawn, drawError))
		{
			std::printf("mismatch\t%s\t%s\t%s\tdraw-setup\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(),
				firstLine(drawError).c_str());
			++mismatches;
			continue;
		}
		draws += drawn.draws;
		kept += drawn.keptPixels;
		if (drawn.keptPixels == 0 && !drawn.difference)
		{
			std::printf("vacuous\t%s\t%s\t%s\tevery pixel discarded in every draw\n", hash.c_str(), model.c_str(),
				item.name.c_str());
			++vacuous;
		}
		if (mode == Mode::Mutate || mode == Mode::Ulp)
		{
			for (unsigned attempt = 1; !drawn.difference && attempt < mutationAttempts; ++attempt)
			{
				auto fallback = pristine;
				const auto next = ShaderTrial::mutateArithmetic(fallback, mode == Mode::Ulp, attempt);
				if (!next)
					break;
				if (!drawer.compare(*glslang, fallback, drawn, drawError))
					break;
				draws += drawn.draws;
				std::printf("fallback\t%s\t%s\t%s\tattempt %u\t%s\tafter %s\n", hash.c_str(), model.c_str(),
					item.name.c_str(), attempt, drawn.difference ? "detected" : "undetected", next->c_str());
				if (!drawn.difference)
					mutation += "; " + *next;
			}
			if (drawn.difference)
				++tally.pixels;
			else
			{
				std::printf("undetected\t%s\t%s\t%s\t%s\n", hash.c_str(), model.c_str(), item.name.c_str(),
					mutation.c_str());
				++undetected;
			}
			continue;
		}
		if (drawn.difference)
		{
			std::printf("mismatch\t%s\t%s\t%s\tpixels\t%s: %s, %u of 64 pixels differ\n", hash.c_str(), model.c_str(),
				item.name.c_str(), drawn.difference->probe.c_str(), drawn.difference->detail.c_str(), drawn.changedPixels);
			++mismatches;
			continue;
		}
		++tally.pixels;
	}
	unsigned programs = 0, own = 0;
	for (const auto &[model, tally] : tallies)
	{
		std::printf("model\t%s\tprograms=%u\town=%u\tspirv-val=%u\tinterface=%u\t%s=%u\n", model.c_str(), tally.programs,
			tally.own, tally.valid, tally.interface,
			mode == Mode::Mutate || mode == Mode::Ulp ? "detected" : mode == Mode::Shape ? "shape-equal" : "pixels", tally.pixels);
		programs += tally.programs;
		own += tally.own;
	}
	unsigned refused = 0;
	for (const auto &[reason, count] : unsupported)
	{
		std::printf("unsupported\t%u\t%s\n", count, reason.c_str());
		refused += count;
	}
	std::printf("total\tprograms=%u\town=%u\tunsupported=%u\tmismatches=%u\tdraws=%u\tkept-pixels=%u\tvacuous=%u\n", programs,
		own, refused, mismatches, draws, kept, vacuous);
	if (mode == Mode::Mutate || mode == Mode::Ulp || mode == Mode::ShapeMutate || contractionSplit)
		std::printf("mutate\tunmutable=%u\tundetected=%u\n", unmutable, undetected);
	if (mode == Mode::Shape)
		std::printf("shape\tequal=%u\tequal-apart-from-branches=%u\tdiffers=%u\n", shapeEqual, shapeBranches, shapeDiffer);
	if (mode == Mode::Contraction && !contractionSplit)
		std::printf("contraction\tsame=%u\tdiffers=%u\n", shapeEqual, shapeDiffer);
	return mismatches || undetected || vacuous ? 1 : 0;
}
