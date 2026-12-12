#pragma once

#include <atomic>
#include <cstdint>
#include <span>

namespace RetailShader
{

struct TokenHashes
{
	uint64_t bytecode = 0;
	uint64_t check = 0;
};

inline std::atomic<uint64_t> tokenHashCounter{0};

inline uint64_t bytecodeHash(std::span<const uint32_t> tokens)
{
	uint64_t hash = 0xcbf29ce484222325ull;
	for (const uint32_t token : tokens)
		for (unsigned i = 0; i < 4; ++i)
		{
			hash ^= (token >> (i * 8)) & 0xffu;
			hash *= 0x100000001b3ull;
		}
	return hash;
}

inline uint64_t checkHash(std::span<const uint32_t> tokens)
{
	uint64_t hash = 0x9e3779b97f4a7c15ull;
	for (const uint32_t token : tokens)
	{
		hash ^= token;
		hash *= 0xff51afd7ed558ccdull;
		hash ^= hash >> 33;
	}
	return hash;
}

inline TokenHashes tokenHashes(std::span<const uint32_t> tokens)
{
	tokenHashCounter.fetch_add(1, std::memory_order_relaxed);
	return {bytecodeHash(tokens), checkHash(tokens)};
}

inline uint64_t tokenHashCalls()
{
	return tokenHashCounter.load(std::memory_order_relaxed);
}

}
