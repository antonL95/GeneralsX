#pragma once

namespace UiResolution
{
struct UiSize
{
	int w;
	int h;
	friend bool operator==(const UiSize& a, const UiSize& b) { return a.w == b.w && a.h == b.h; }
};

inline UiSize fitInside(UiSize game, UiSize drawable)
{
	if (game.w <= 0 || game.h <= 0 || drawable.w <= 0 || drawable.h <= 0)
		return game;
	if (game.w <= drawable.w && game.h <= drawable.h)
		return game;
	const double scaleX = static_cast<double>(drawable.w) / static_cast<double>(game.w);
	const double scaleY = static_cast<double>(drawable.h) / static_cast<double>(game.h);
	const double scale = scaleX < scaleY ? scaleX : scaleY;
	int w = static_cast<int>(static_cast<double>(game.w) * scale);
	int h = static_cast<int>(static_cast<double>(game.h) * scale);
	w &= ~1;
	h &= ~1;
	if (w < 2)
		w = 2;
	if (h < 2)
		h = 2;
	return UiSize{w, h};
}
}
