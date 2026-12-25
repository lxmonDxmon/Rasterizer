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

	// create box made of 5 rectangles made of two triangles
	std::vector<float> triangles;
	auto addCuboid = [&](unsigned mask, std::array<float, 2> x, std::array<float, 2> z, std::array<float, 2> y, std::array<float, 3> c, std::array<float, 3> u, std::array<float, 3> v)
	{
			std::array p{ &c[0], &c[0],&c[0],&x[0],&y[0],&z[0],&u[0],&v[0] };
			// extract bits
			auto ext = [](auto m, unsigned n, unsigned b = 1) {
				return (m >> (n * b)) & ~(~0u << b);
				};
			for (unsigned m : std::array{ 0x960339,0xA9F339,0x436039,0x4C6F39,0x406C39,0x4F6339 }) { // bottom, top, four sides
				if (std::uint64_t s = (m >> 23) * 0b11'000'111 * (~0llu / 255); mask & m) {
					for (unsigned n = 0; n < 6 * 8; ++n) {
						triangles.push_back(p[n % 8][ext(m, ext(012345444u, n % 8, 3) * 4 - ext(0123341u, n / 8, 3)) << ext(s, n)]);
					}
				}
			}
	};
	addCuboid(7 << 20, { -10,10 }, { -10,10 }, { -10,10 }, { 1, 1, 1 }, { 0,1,1 }, { 0,1,1 });
	// Erase the third wall to make the box open
	triangles.erase(triangles.begin() + 2 * 6 * 8, triangles.begin() + 3 * 6 * 8);

	std::tuple r{ 0.f, 0.f, .2f };             // Rotation momentum vector (nonzero indicates view is still rotating)
	std::tuple m{ 0.f, 0.f, 0.f };             // Movement momentum vector (nonzero indicates player is still moving)
	std::tuple l{ 6.9f, 0.146f, -21.f };       // Camera location (X,Y,Z) coordinate
	float aa = 0.094, ab = -0.11, ac = -0.021, ad = 1;  // View rotation quaternion
	float tform[12]{};                       // View rotation matrix (calculated from the quaternion)
	// Generate the perspective projection and unprojection functions
	auto [PerspectiveProject, PerspectiveUnproject] = [](int W, int H, float fov) {
		std::tuple center{ W * .5f, H * .5f }, size = center, aspect{ 1.f, W * 1.f / H };
		auto scale = mult(size, aspect, 1.f / std::tan(fov / 2.f * (std::atan(1.f) / 45.f)));
		// Converting 3D x,y,z into 2D X & Y follows this formula (rectilinear projection):
		//    X = xcenter + x * hscale / z
		//    Y = ycenter + y * vscale / z
		return std::pair{ [=](const auto& point) { // PerspectiveProject function
			return mult<std::plus<void>>(mult(scale, point, 1 / std::get<2>(point)), center);
		},
		// Doing the same in reverse, getting 3D x,y,z from 2D X & Y,
		// can be done as follows, but requires that we already know z:
		//    x = (X - xcenter) * z / hscale
		//    y = (Y - ycenter) * z / vscale
		[=](const auto& point, float z) { // PerspectiveUnproject function
			return std::tuple_cat(mult<std::divides<void>>(mult(mult<std::minus<void>>(point, center), z), scale), std::tuple{ z });
		} };
	} (WIDTH, HEIGHT, 120.f /* degrees */);

	for (std::map<int, bool> keys; !keys[SDLK_ESCAPE]; ) {
		// Process events.
		SDL_Event ev;
		while (SDL_PollEvent(&ev))
			switch (ev.type) {
			case SDL_EVENT_QUIT: 
				keys[SDLK_ESCAPE] = true; 
				break;
			case SDL_EVENT_KEY_DOWN: 
				keys[ev.key.key] = true; 
				break;
			case SDL_EVENT_KEY_UP:   
				keys[ev.key.key] = false; 
				break;
			}
		// Mouse input is not handled for now.
		bool up = keys[SDLK_UP] || keys[SDLK_KP_8];
		bool down = keys[SDLK_DOWN] || keys[SDLK_KP_2], alt = keys[SDLK_LALT] || keys[SDLK_RALT];
		bool left = keys[SDLK_LEFT] || keys[SDLK_KP_4], rleft = keys[SDLK_A] || keys[SDLK_KP_7];
		bool right = keys[SDLK_RIGHT] || keys[SDLK_KP_6], rright = keys[SDLK_D] || keys[SDLK_KP_9];
		bool fwd = keys[SDLK_W], sup = keys[SDLK_KP_MINUS], sleft = keys[SDLK_KP_1];
		bool back = keys[SDLK_S], sdown = keys[SDLK_KP_PLUS], sright = keys[SDLK_KP_3];
		// Change the rotation momentum vector (r) with hysteresis: newvalue = oldvalue*(1-eagerness) + input*eagerness
		r = mult<std::plus<void>>(mult(r, .9f), mult({ 0.f + (up - down) * !alt,
												   0.f + (right - left) * !alt,
												   0.f + (rright - rleft) }, .1f));
		if (float rlen = length(r); rlen > 1e-3f) { // Still rotating?
			// Create rotation change quaternion (q) relative to the direction that the camera looks
			// by multiplying the rotation momentum vector (r) with the current rotation matrix.
			float theta = rlen * .03f, c = std::cos(theta * .5f), s = std::sin(theta * .5f) / rlen;
			std::tuple q{ c,
						  s * dot(r,{ tform[0],tform[4],tform[8] }),
						  s * dot(r,{ tform[1],tform[5],tform[9] }),
						  s * dot(r,{ tform[2],tform[6],tform[10] }) };
			// Update the rotation quaternion (a) by multiplying it by the rotation change quaternion (q):
			std::tie(aa, ab, ac, ad) = normalized(std::tuple{ dot(q,{ aa,-ab,-ac,-ad }),
														   dot(q,{ ab, aa,-ad, ac }),
														   dot(q,{ ac, ad, aa,-ab }),
														   dot(q,{ ad,-ac, ab, aa }) });
			// Convert the rotation quaternion (a) into rotation matrix using formula from Wikipedia:
			//auto a = Mul(std::array{aa,aa,aa,ab,ab,ab,ac,ac,ad}, {ab,ac,ad,ab,ac,ad,ac,ac,ad});
			//auto b = Mul({a[0],a[1],a[2]},-1);
			//std::array slices[]{-aa*ab,-aa*ac,-aa*ad, aa*ab, aa*ac, aa*ad, ab*ab, ab*ac, ab*ad, ac*ac, ac*ac, ad*ad };
			//                    0      1      2       3      4      5      6      7      8      9      10     11
			tform[0] = 1 - 2 * (ac * ac + ad * ad); tform[4] = 2 * (ab * ac + aa * ad); tform[8] = 2 * (ab * ad - aa * ac);
			tform[1] = 2 * (ab * ac - aa * ad); tform[5] = 1 - 2 * (ab * ab + ad * ad); tform[9] = 2 * (ac * ad + aa * ab);
			tform[2] = 2 * (ab * ad + aa * ac); tform[6] = 2 * (ac * ad - aa * ab); tform[10] = 1 - 2 * (ab * ab + ac * ac);
		}
		// Camera movement vector
		std::array M{ 0.f + ((sleft || (alt && left)) - (sright || (alt && right))),
					  0.f + ((sdown || (alt && down)) - (sup || (alt && up))),
					  0.f + (fwd - back) };
		float mlen = 2 * length(M); if (mlen < 1e-3f) mlen = 1;
		// Multiply with rotation matrix (tform) and apply with hysteresis to movement momentum vector (m).
		m = mult<std::plus<void>>(mult(m, .9f), mult({ dot(M,{ tform[0],tform[4],tform[8] }),
												   dot(M,{ tform[1],tform[5],tform[9] }),
												   dot(M,{ tform[2],tform[6],tform[10] }) }, .1f / mlen));
		// Add the movement momentum vector (m) to the camera position (l), thereby moving the camera
		l = mult<std::plus<void>>(l, m);

		// Render graphics
		Uint32 pixels[WIDTH * HEIGHT] = {};
		for (unsigned p = 0; p < triangles.size(); p += 24) {
			// Translate, rotate, and perspective project the triangles
			auto f = [&](unsigned p) {
					auto xyz = mult<std::minus<void>>({ triangles[p + 3],triangles[p + 4],triangles[p + 5] }, l);
					std::array r{ -dot(xyz,{ tform[0],tform[1],tform[2] }),
								  dot(xyz,{ tform[4],tform[5],tform[6] }),
								  dot(xyz,{ tform[8],tform[9],tform[10] }) };
					auto [vx, vy] = PerspectiveProject(r);
					return std::tuple{ vx,vy, r[2], triangles[p + 6] * txW, triangles[p + 7] * txH };
				};
			drawPolygon(
				f(p + 0), f(p + 8), f(p + 16),
				[&](int x, int y, float, int u, int v) {
					if (y >= 0 && x >= 0 && y < HEIGHT && x < WIDTH) {
						pixels[y * WIDTH + x] = bitmap[(u % txW) * txW + v % txH];
					}
				});
		}
		SDL_UpdateTexture(texture, nullptr, pixels, 4 * WIDTH);
		SDL_RenderTexture(renderer, texture, nullptr, nullptr);
		SDL_RenderPresent(renderer);

		SDL_Delay(1000 / 60);
	}
}