#include "Rasterize.h"
#include "Slope.h"

#include <map>
#include <array>
#include <ranges>
#include <vector>
#include <numbers>
#include <cstdint>

template <typename T>
void drawPolygon(T p0, T p1, T p2, auto&& plot) requires requires { typename std::tuple_size<T>; } {
	constexpr size_t SIZE = std::tuple_size_v<T>;
	using SlopeData = std::array<Slope, SIZE-1>;

	rasterizeTriangle(
		// the three points of the triangle
		&p0, &p1, &p2,
		// getXY
		[&](const auto& p) { return std::tuple{ int(std::get<0>(p)), int(std::get<1>(p)) }; },
		// makeLine
		[&](const auto* from, const auto* to, int numSteps) {
			SlopeData result;
			// get x coordinates for start and end
			result[0] = Slope(std::get<0>(*from), std::get<0>(*to), numSteps);

			// get colors
			[&]<std::size_t...p>(std::index_sequence<p...>) {
				((result[p + 1] = Slope(std::get<p + 2>(*from), std::get<p + 2>(*to), numSteps)), ...);
			}
			(std::make_index_sequence<SIZE - 2>{});

			return result;
		},
		// drawScanline
		[&](int y, SlopeData& left, SlopeData& right) {
			int x = left[0].get(), endX = right[0].get();

			std::array<Slope, SIZE - 2> colors;

			for (size_t i = 0; i < SIZE - 2; i++) {
				// numSteps = number of pixels in this scanline
				int numSteps = endX - x;
				colors[i] = Slope(left[i + 1].get(), right[i + 1].get(), numSteps);
			}

			// draw each pixel
			for (; x < endX; x++) {
				std::apply([&](auto...args) {plot(x, y, args.get()...); }, colors);

				// after the pixel is drawn, update the color values
				for (auto& color : colors)
					color.advance();
			}

			// after the line is drawn, update both x coordinates
			for (auto& line : left)
				line.advance();
			for (auto& line : right)
				line.advance();
		});
}

#include "Mesh.h"
#include <SDL3/SDL.h>

int main() {
	const int WIDTH{ 424 }, HEIGHT{ 240 };
	// create screen
	SDL_Window* window = SDL_CreateWindow("Rasterizer", WIDTH * 4, HEIGHT * 4, SDL_WINDOW_RESIZABLE);
	SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
	SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);

	// create triangle field across the whole screen
	std::vector<std::array<std::array<int, 2>, 3>> triangles(CreateTriangleMesh(WIDTH, HEIGHT, 20));

	for (bool interrupted = false; !interrupted; ) {
		// process events
		for (SDL_Event ev; SDL_PollEvent(&ev); ) {
			switch (ev.type) {
			case SDL_EVENT_QUIT:
				interrupted = true;
				break;
			}
		}

		// render
		Uint32 pixels[WIDTH * HEIGHT]{};
		int color = 0xFFAA55, b = 19;

		for (auto& t : triangles) {
			color = ((color << b) | (unsigned(color) >> (32 - b)));
			std::tuple p0{ t[0][0], t[0][1], ((color >> 0) & 0xFF), ((color >> 8) & 0xFF), ((color >> 16) & 0xFF) };

			color = ((color << b) | (unsigned(color) >> (32 - b)));
			std::tuple p1{ t[1][0], t[1][1], ((color >> 0) & 0xFF), ((color >> 8) & 0xFF), ((color >> 16) & 0xFF) };

			color = ((color << b) | (unsigned(color) >> (32 - b)));
			std::tuple p2{ t[2][0], t[2][1], ((color >> 0) & 0xFF), ((color >> 8) & 0xFF), ((color >> 16) & 0xFF) };

			drawPolygon(p0, p1, p2, [&](int x, int y, int r, int g, int b) {
				pixels[y * WIDTH + x] = b + (g << 8) + (r << 16);
				});
		}

		SDL_UpdateTexture(texture, nullptr, pixels, 4 * WIDTH);
		SDL_RenderTexture(renderer, texture, nullptr, nullptr);
		SDL_RenderPresent(renderer);

		SDL_Delay(1000 / 60);
	}
}