#pragma once

#include <cstddef>
#include <cstring>

template <size_t S>
size_t w3dNameLength(const char (&field)[S])
{
	return strnlen(field, S);
}

template <size_t D, size_t S>
void w3dNameCopy(char (&dst)[D], const char (&src)[S])
{
	static_assert(D > S, "Destination buffer must hold the source field plus NUL");
	const size_t len = w3dNameLength(src);
	std::memcpy(dst, src, len);
	dst[len] = '\0';
}
