// Standalone CPU-only benchmark; see docs/STARTUP_PERFORMANCE.md.
#include "../src/render/font.h"
#include "../src/platform/platform.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace platform {
void log(const char *format, ...) {
	va_list args;
	va_start(args, format);
	vfprintf(stderr, format, args);
	fputc('\n', stderr);
	va_end(args);
}
}

// Excludes the actual GL texture upload and GPU/driver costs.
Texture make_texture(int width, int height, const uint8_t *) {
	Texture texture;
	texture.id = 1;
	texture.width = width;
	texture.height = height;
	return texture;
}

int main() {
	using clock = std::chrono::steady_clock;
	const auto begin = clock::now();
	std::vector<std::string> fallbacks;
	for (const char *script : { "Arabic", "Hebrew", "Devanagari", "Bengali", "Tamil", "Telugu", "Malayalam", "Kannada",
				 "Gujarati", "Gurmukhi", "Sinhala", "Thai", "Lao", "Khmer", "Myanmar", "Armenian", "Georgian", "Ethiopic" }) {
		fallbacks.push_back(std::string("assets/fonts/NotoSans") + script + "-SemiBold.ttf");
	}
	fallbacks.push_back("assets/fonts/NotoSansCJKsc-Medium.ttf");
	Font::set_fallbacks(fallbacks);
	static Font fonts[6];
	const char *paths[] = { "Inter-Bold.ttf", "Inter-SemiBold.ttf", "Inter-Medium.ttf",
		"Inter-Regular.ttf", "Inter-Regular.ttf", "Inter-SemiBold.ttf" };
	const int sizes[] = { 48, 32, 24, 20, 16, 42 };
	for (int i = 0; i < 6; ++i) {
		if (!fonts[i].load(std::string("assets/fonts/") + paths[i], sizes[i])) return 1;
	}
	const auto end = clock::now();
	printf("fallback checks and six font loads (CPU, no GL): %.3f ms\n",
			std::chrono::duration<double, std::milli>(end - begin).count());
}
