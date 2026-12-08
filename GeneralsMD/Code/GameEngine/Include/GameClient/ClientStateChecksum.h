#pragma once

#include <cstddef>

class Drawable;

namespace ClientStateChecksum
{
bool enabled();
void write(Drawable* first, std::size_t deferredDestroys);
}
