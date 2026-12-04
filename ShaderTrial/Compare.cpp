#include "Compare.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ShaderTrial
{

double printComparison(const std::string &title, const Frame &a, const Frame &b, const std::vector<uint8_t> &mask)
{
	if (a.rgba.size() != b.rgba.size() || mask.size() * 4 != a.rgba.size())
	{
		std::printf("%s: size mismatch\n", title.c_str());
		return 1.0;
	}
	size_t compared = 0, edges = 0, over1 = 0, over2 = 0, over8 = 0;
	double sum = 0.0, worst = 0.0;
	size_t worstAt = 0;
	for (size_t i = 0; i < mask.size(); ++i)
	{
		if (mask[i] == 2)
			++edges;
		if (mask[i] != 1)
			continue;
		++compared;
		double pixel = 0.0;
		for (unsigned c = 0; c < 4; ++c)
			pixel = std::max(pixel, static_cast<double>(std::fabs(a.rgba[i * 4 + c] - b.rgba[i * 4 + c])));
		sum += pixel;
		if (pixel > worst)
		{
			worst = pixel;
			worstAt = i;
		}
		over1 += pixel > 1.0 / 255.0;
		over2 += pixel > 2.0 / 255.0;
		over8 += pixel > 8.0 / 255.0;
	}
	std::printf("%s: %zu interior pixels (%zu edge pixels skipped), max %.6f (%.2f/255) at %zu,%zu, mean %.7f, "
		">1/255 %zu, >2/255 %zu, >8/255 %zu\n",
		title.c_str(), compared, edges, worst, worst * 255.0, worstAt % a.width, worstAt / a.width,
		compared ? sum / double(compared) : 0.0, over1, over2, over8);
	return worst;
}

}
