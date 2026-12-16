#include "../src/net/byte_source.h"
#include "../src/net/http.h"
#include "../src/net/range_reader.h"
#include "../src/video/video_player.h"

#include <SDL2/SDL.h>

#include <chrono>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <sys/resource.h>
#include <thread>
#include <vector>

bool ByteSource::supports(const std::string &url) { return url.rfind("http://", 0) == 0; }
std::unique_ptr<ByteSource> ByteSource::create(const std::string &url, const std::vector<std::string> &headers, bool reduced) {
	return std::unique_ptr<ByteSource>(new RangeReader(url, headers, reduced));
}
namespace platform {
double now() {
	using namespace std::chrono;
	return duration<double>(steady_clock::now().time_since_epoch()).count();
}
void log(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}
} // namespace platform
namespace images { void trim_vram(size_t) {} }
Texture make_texture(int w, int h, const uint8_t *) { return Texture{1, w, h, w}; }
std::unique_ptr<VideoPlayer> create_ffmpeg_player();

int main(int argc, char **argv) {
	if (argc != 2 || !http::backend_init()) return 2;
	SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
	if (SDL_Init(SDL_INIT_AUDIO) != 0) return 2;
	std::atomic<bool> stop_load{false};
	std::atomic<int> image_requests{0}, image_errors{0};
	std::vector<std::thread> artwork;
	const std::string url(argv[1]);
	const std::string poster = url.substr(0, url.rfind('/') + 1) + "poster.png";
	for (int i = 0; i < 4; ++i) {
		artwork.emplace_back([&] {
			while (!stop_load) {
				http::Request request;
				request.url = poster;
				if (http::perform(request).ok()) ++image_requests;
				else ++image_errors;
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
		});
	}
	struct Join {
		std::atomic<bool> &stop;
		std::vector<std::thread> &threads;
		~Join() { stop = true; for (std::thread &thread : threads) thread.join(); }
	} join{stop_load, artwork};
	const double started = platform::now();
	auto player = create_ffmpeg_player();
	player->open(argv[1], {}, 0);
	const double deadline = platform::now() + 20;
	while (platform::now() < deadline && player->state() != VideoPlayer::PLAYING &&
			player->state() != VideoPlayer::FAILED) {
		player->update();
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	if (player->state() != VideoPlayer::PLAYING) {
		fprintf(stderr, "opening failed: %s\n", player->error().c_str());
		return 3;
	}
	fprintf(stderr, "local HTTP first playing state: %.3f s\n", platform::now() - started);
	const auto subtitles = player->subtitle_tracks();
	if (player->audio_tracks().empty() || subtitles.empty()) return 4;
	player->set_subtitle_track(subtitles[0].id);
	player->seek(1.0);
	bool frame_seen = false;
	const double until = platform::now() + 2.0;
	while (platform::now() < until) {
		player->update();
		if (player->state() == VideoPlayer::FAILED) return 5;
		frame_seen = frame_seen || player->frame().valid();
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	if (!frame_seen) return 6;
	player.reset();
	stop_load = true;
	for (std::thread &thread : artwork) thread.join();
	artwork.clear();
	if (!image_requests || image_errors) return 7;
	fprintf(stderr, "concurrent artwork HTTP requests: %d\n", image_requests.load());
	struct rusage usage {};
	if (getrusage(RUSAGE_SELF, &usage) == 0) fprintf(stderr, "desktop peak RSS: %ld KiB\n", usage.ru_maxrss);
	SDL_Quit();
	return 0;
}
