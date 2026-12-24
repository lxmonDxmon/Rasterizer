#include "Rasterize.h"
#include "Slope.h"
#include "3DMath.h"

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

	const int txW{ 256 }, txH{ 256 };
	unsigned bitmap[txW * txH];

	for (int y = 0; y < txW; y++) {
		for (int x = 0; x < txH; x++) {
			int l{ std::min(0x1FF >> std::min({ x, y, txW - 1 - x, txH - 1 - y, 31 }), 255) };
			int d{ std::clamp<int>(255 - 50 * std::pow(std::hypot(x / float(txW / 2) - 1.0f, y / float(txH / 2) - 1.0f) * 4, 2.0f), 0, 50) };
			int r = (~x & ~y) & 255, g = (x & ~y) & 255, b = (~x & y) & 255;
			bitmap[y * txW + x] = std::min(std::max(r - d, l), 255) * 65536 + std::min(std::max(g - d, l), 255) * 256 + std::min(std::max(b - d, l), 255);
		}
	}

	// create rectangle made of two triangles
	std::vector<std::array<std::array<float, 4>, 3>> triangles{
		{ std::array{ 120.0f, 40.0f, 0.0f, 0.0f },{ 300, 40, 0, txH },{ 300, 200, txW, txH } },
		{ std::array{ 120.0f, 40.0f, 0.0f, 0.0f },{ 300, 200, txW, txH },{ 120, 200, txW, 0 } }
	};

	int rotating = 0, resizing = 0, mouseX = 0, mouseY = 0; bool drag = false;
	auto cursor_hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_MOVE);
	auto cursor_normal = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
	auto cursor_move = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_MOVE);
	SDL_SetCursor(cursor_normal);

	for (bool interrupted = false; !interrupted; ) {
		// process events
		for (SDL_Event ev; SDL_PollEvent(&ev); ) {
			switch (ev.type) {
			case SDL_EVENT_QUIT:
				interrupted = true;
				break;
			case SDL_EVENT_MOUSE_MOTION:
				mouseX = ev.motion.x;
				mouseY = ev.motion.y;
				break;
			case SDL_EVENT_MOUSE_BUTTON_DOWN: if (ev.button.button == 1) drag = true; break;
			case SDL_EVENT_MOUSE_BUTTON_UP:   if (ev.button.button == 1) drag = false; break;
			case SDL_EVENT_KEY_DOWN:
			case SDL_EVENT_KEY_UP:
				if (ev.key.key == SDLK_ESCAPE) interrupted = true;
				int rotate = (ev.key.key == SDLK_A) ? 1 : (ev.key.key == SDLK_D) ? 2 : 0;
				int resize = (ev.key.key == SDLK_Q) ? 1 : (ev.key.key == SDLK_E) ? 2 : 0;
				resize |= (ev.key.key == SDLK_Z) ? 4 : (ev.key.key == SDLK_C) ? 8 : 0;
				if (ev.type == SDL_EVENT_KEY_DOWN) rotating |= rotate; else rotating &= ~rotate;
				if (ev.type == SDL_EVENT_KEY_DOWN) resizing |= resize; else resizing &= ~resize;
			}
			if (rotating)
			{
				float angle = ((rotating & 2) - 2 * (rotating & 1)) * 0.01;
				float s = std::sin(angle), c = std::cos(angle);
				for (auto& t : triangles)
					for (auto& p : t)
					{
						float x = (p[0] - WIDTH / 2) * c - (p[1] - HEIGHT / 2) * s;
						float y = (p[0] - WIDTH / 2) * s + (p[1] - HEIGHT / 2) * c;
						p[0] = x + WIDTH / 2;
						p[1] = y + HEIGHT / 2;
					}
			}
			if (resizing)
			{
				float yfactor = std::pow(1.04f, ((resizing & 2) - 2 * (resizing & 1)) / 2.f);
				float xfactor = std::pow(1.04f, ((resizing & 8) - 2 * (resizing & 4)) / 8.f);
				for (auto& t : triangles)
					for (auto& p : t)
					{
						p[0] = (p[0] - WIDTH / 2) * xfactor + WIDTH / 2;
						p[1] = (p[1] - HEIGHT / 2) * yfactor + HEIGHT / 2;
					}
			}
			// Works perfectly as long as it stays as a parallelogram!

			// Check what's under mouse cursor
			if (1)
			{
				int width, height;
				SDL_GetWindowSize(window, &width, &height);
				int mx = mouseX * WIDTH / width, my = mouseY * HEIGHT / height;

				bool draggable = false;
				for (auto& t : triangles)
					for (auto& p : t)
					{
						auto& x = p[0], & y = p[1];
						if ((x - mx) * (x - mx) + (y - my) * (y - my) < 26 * 26)
						{
							draggable = true;
							if (drag) { x = mx; y = my; }
						}
					}
				SDL_SetCursor(draggable ? (drag ? cursor_move : cursor_hand) : cursor_normal);
			}
		}

		// render
		Uint32 pixels[WIDTH * HEIGHT]{};
		int color = 0xFFAA55, b = 19;

		for (auto& t : triangles) {
			drawPolygon(t[0], t[1], t[2], [&](int x, int y, int u, int v) {
				if (y >= 0 && x >= 0 && y < HEIGHT && x < WIDTH)
					pixels[y * WIDTH + x] = bitmap[(u % txH) * txW + v % txW];
				});
		}

		SDL_UpdateTexture(texture, nullptr, pixels, 4 * WIDTH);
		SDL_RenderTexture(renderer, texture, nullptr, nullptr);
		SDL_RenderPresent(renderer);

		SDL_Delay(1000 / 60);
	}
}