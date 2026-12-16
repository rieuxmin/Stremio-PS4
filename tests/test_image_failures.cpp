#include <atomic>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <new>

namespace {
std::atomic<int> stb_allocations{0};
std::atomic<size_t> fail_size{0};

void *tracked_malloc(size_t size) {
	void *p = std::malloc(size);
	if (p) ++stb_allocations;
	return p;
}
void *tracked_realloc(void *old, size_t size) {
	void *p = std::realloc(old, size);
	if (!old && p) ++stb_allocations;
	return p;
}
void tracked_free(void *p) {
	if (p) --stb_allocations;
	std::free(p);
}
} // namespace

void *operator new(size_t size) {
	if (size && fail_size == size) {
		fail_size = 0;
		throw std::bad_alloc();
	}
	if (void *p = std::malloc(size ? size : 1)) return p;
	throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, size_t) noexcept { std::free(p); }

#define STBI_MALLOC(size) tracked_malloc(size)
#define STBI_REALLOC(p, size) tracked_realloc(p, size)
#define STBI_FREE(p) tracked_free(p)
#include "../src/net/images.cpp"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb/stb_image_write.h"

namespace platform {
void log(const char *, ...) {}
std::string data_dir() { std::abort(); }
bool read_file(const std::string &, std::string &) { std::abort(); }
bool write_file(const std::string &, const std::string &) { std::abort(); }
bool remove_file(const std::string &) { std::abort(); }
}
namespace http {
void send(const Request &, Callback, Callback) { std::abort(); }
}
namespace theme {
int image_cache_limit_mb() { std::abort(); }
}

int main(int argc, char **argv) {
	if (argc != 2) return 1;
	std::ifstream file(argv[1], std::ios::binary);
	std::string raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	int w = 0, h = 0, components = 0;
	if (!stbi_info_from_memory(reinterpret_cast<const stbi_uc *>(raw.data()), raw.size(), &w, &h, &components)) return 2;
	const size_t bytes = w > 640 ? static_cast<size_t>(w / 2) * (h / 2) * 4 : static_cast<size_t>(w) * h * 4;
	images::Decoded image;
	std::string error;
	fail_size = bytes;
	if (images::decode_bytes(raw, image, error) || fail_size != 0 || error.empty()) return 3;
	if (stb_allocations != 0) return 4;
	if (!images::decode_bytes(raw, image, error) || image.rgba.empty()) return 5;
	if (stb_allocations != 0) return 6;

	auto png = [](int height) {
		const int width = 1920;
		const size_t stride = width * 3;
		std::vector<uint8_t> pixels(stride * height, 0);
		for (int y = 0; y < 30; ++y) {
			for (int x = 0; x < width; ++x) {
				pixels[(size_t)y * stride + x * 3 + 2] = 255;
				pixels[(size_t)(height - 1 - y) * stride + x * 3] = 255;
			}
		}
		std::string result;
		stbi_write_png_to_func([](void *context, void *data, int size) {
			static_cast<std::string *>(context)->append(static_cast<const char *>(data), size);
		}, &result, width, height, 3, pixels.data(), (int)stride);
		return result;
	};
	const std::string tall = png(1440);
	images::Decoded fitted;
	if (!images::decode_bytes(tall, fitted, error, true, true) ||
			fitted.width != 1440 || fitted.height != 1080) {
		std::fprintf(stderr, "fit decode: %s (%dx%d)\n", error.c_str(), fitted.width, fitted.height);
		return 7;
	}
	if (fitted.rgba[2] < 200 || fitted.rgba[(size_t)(fitted.height - 1) * fitted.width * 4] < 200) return 8;
	images::Decoded cropped;
	if (!images::decode_bytes(tall, cropped, error, true) ||
			cropped.width != 1920 || cropped.height != 1080 || cropped.rgba[2] > 10) return 9;
	images::Decoded almost_hd;
	if (!images::decode_bytes(png(800), almost_hd, error, true) ||
			almost_hd.width != 1920 || almost_hd.height != 1080) return 10;
	images::Decoded too_small;
	if (images::decode_bytes(png(799), too_small, error, true)) return 11;
	for (int width : { 300, 301, 320 }) {
		const int height = 450;
		AVFrame *frame = av_frame_alloc();
		if (!frame) return 13;
		frame->format = AV_PIX_FMT_YUV420P;
		frame->width = width;
		frame->height = height;
		if (av_frame_get_buffer(frame, 32) < 0) return 14;
		for (int y = 0; y < height; ++y)
			std::memset(frame->data[0] + y * frame->linesize[0], 128, width);
		for (int plane = 1; plane <= 2; ++plane)
			for (int y = 0; y < (height + 1) / 2; ++y)
				std::memset(frame->data[plane] + y * frame->linesize[plane], 128, (width + 1) / 2);
		SwsContext *sws = sws_getContext(width, height, AV_PIX_FMT_YUV420P, width, height,
				AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
		if (!sws) return 15;
		std::vector<uint8_t> pixels;
		const bool ok = images::scale_rgba(sws, frame->data, frame->linesize, height, width, height, pixels);
		sws_freeContext(sws);
		av_frame_free(&frame);
		if (!ok || pixels.size() != (size_t)width * height * 4 ||
				pixels[3] != 255 || pixels.back() != 255) return 16;
	}
	return stb_allocations == 0 ? 0 : 12;
}
