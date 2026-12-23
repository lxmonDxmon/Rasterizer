#ifndef RASTERIZE_H
#define RASTERIZE_H

#include <tuple>
#include <utility>
#include <type_traits>

template <typename P>
void rasterizeTriangle
	(const P* p0, const P* p1, const P* p2,	// the 3 points of the triangle
	auto&& getXY, // a functor to retrieve the xy coordinates from the points
	auto&& makeLine, // a functor to make a line between two points
	auto&& drawScanline) // a functor to draw a line between coordinates from the left and right lines
{
	auto [x0, y0, x1, y1, x2, y2] = std::tuple_cat(getXY(*p0), getXY(*p1), getXY(*p2));

	// sort points by y coordinate, putting topmost point first
	// if y coordinates are equal, sort by x coordinates instead
	if (std::tie(y1, x1) < std::tie(y0, x0)) {
		std::swap(x0, x1);
		std::swap(y0, y1);
		std::swap(p0, p1);
	}
	if (std::tie(y2, x2) < std::tie(y0, x0)) {
		std::swap(x0, x2);
		std::swap(y0, y2);
		std::swap(p0, p2);
	}
	if (std::tie(y2, x2) < std::tie(y1, x1)) {
		std::swap(x1, x2);
		std::swap(y1, y2);
		std::swap(p1, p2);
	}

	// early return if triangle has no area
	if (y0 == y2)
		return;

	// determine if the short side is on the left or the right
	// false = left, true = right
	bool shortSide{ (y1 - y0) * (x2 - x0) < (x1 - x0) * (y2 - y0) }; 

	// create two lines: p0-p1 (short) and p0-p2 (long)
	// one of these is on the left, the other is on the right
	// at y = y1, the p0-p1 line will be replaced with the p1-p2 line
	std::invoke_result_t<decltype(makeLine), P*, P*, int> sides[2];
	sides[!shortSide] = makeLine((p0, p2, y2 - y0)); // line for the long side

	// main rasterizing loop
	for (auto y = y0, endY = y0; ; y++) {
		if (y >= endY) {
			// if y reaches the bottommost point, the triangle is complete
			if (y == y2)
				break;

			// recalculate line for short side since there are 2 of them
			sides[shortSide] = std::apply(makeLine, (y < y1) ? std::tuple(p0, p1, (endY = y1) - y0) : std::tuple(p1, p2, (endY = y2) - y1));
		}

		// draw horizontal line from short side to long side
		drawScanline(y, sides[0], sides[1]);
	}
}

#endif // !RASTERIZE_H
