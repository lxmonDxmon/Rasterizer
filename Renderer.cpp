#include "Rasterize.h"

#include <map>
#include <array>
#include <ranges>
#include <vector>
#include <numbers>
#include <cstdint>

void drawPolygon(std::array<int, 2> p0, std::array<int, 2> p1, std::array<int, 2> p2, auto&& plot) {
	using SlopeData = std::pair<float, float>;

	rasterizeTriangle(
		// the three points of the triangle
		&p0, &p1, &p2,
		// getXY
		[&](const auto& p) { return p; },
		// makeLine
		[&](const auto* from, const auto* to, int numSteps) {
			// get x coordinates for start and end
			int begin{ (*from)[0] }, end{ (*to)[0] };
			// number of steps = number of scanlines
			float invStep = 1.0f / numSteps;
			return SlopeData{ begin, (end - begin) * invStep };
		},
		// drawScanline
		[&](int y, SlopeData& left, SlopeData& right) {
			int x = left.first , endX = right.first;
			// draw each pixel
			for(; x < endX; x++) {
				plot(x, y);
			}

			// after the line is drawn, update both x coordinates
			left.first += left.second;
			right.first += right.second;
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
	std::vector<std::array<std::array<int, 2>, 3>> triangles(CreateTriangleMesh(WIDTH, HEIGHT, 100));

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
		unsigned int color = 0xFFAA55, blank = 0xFFFFFF, duplicate = 0xFFAA55;

		for (auto& p : pixels) {
			p = blank;
		}

		for (auto& t : triangles) {
			color = ((color << 1) | (color >> (32 - 1)));

			drawPolygon(t[0], t[1], t[2], [&](int x, int y) {
				if (pixels[y * WIDTH + x] != blank)
					pixels[y * WIDTH + x] = duplicate;
				else
					pixels[y * WIDTH + x] = (color&0xFFFFFF);
				});
		}

		SDL_UpdateTexture(texture, nullptr, pixels, 4 * WIDTH);
		SDL_RenderTexture(renderer, texture, nullptr, nullptr);
		SDL_RenderPresent(renderer);

		SDL_Delay(1000 / 60);
	}
}