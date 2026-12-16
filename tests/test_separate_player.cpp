#include "../src/video/video_player.h"
#include "../src/net/byte_source.h"

#include <SDL2/SDL.h>

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <new>
#include <stdexcept>
#include <thread>

namespace {
std::string video_file, audio_file, mux_file;
std::atomic<int> reduced_sources{0}, normal_sources{0};
std::atomic<bool> cleanup_started{false}, release_cleanup{false};
std::atomic<bool> blocked_read_started{false};
std::atomic<int> live_sources{0};

class FileSource : public ByteSource {
public:
	explicit FileSource(const std::string &path, bool slow_cleanup = false, int failure = 0)
			: path_(path), slow_cleanup_(slow_cleanup), failure_(failure) { ++live_sources; }
	~FileSource() override {
		if (slow_cleanup_) {
			cleanup_started = true;
			while (!release_cleanup) std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		if (file_) fclose(file_);
		--live_sources;
	}
	bool open() override {
		if (failure_ == 1) throw std::bad_alloc();
		file_ = fopen(path_.c_str(), "rb");
		if (!file_) return false;
		fseek(file_, 0, SEEK_END);
		size_ = ftell(file_);
		return true;
	}
	int read(uint64_t pos, uint8_t *buf, int len) override {
		if (failure_ == 2) throw std::bad_alloc();
		if (failure_ == 3) throw std::runtime_error("injected read failure");
		if (failure_ == 4) {
			blocked_read_started = true;
			while (!aborted_) std::this_thread::sleep_for(std::chrono::milliseconds(1));
			return -1;
		}
		if (aborted_ || fseek(file_, pos, SEEK_SET)) return -1;
		return (int)fread(buf, 1, len, file_);
	}
	uint64_t size() const override { return size_; }
	void abort() override { aborted_ = true; }
	std::string error() override { return file_ ? "" : "file unavailable"; }

private:
	std::string path_;
	FILE *file_ = nullptr;
	uint64_t size_ = 0;
	std::atomic<bool> aborted_{false};
	bool slow_cleanup_ = false;
	int failure_ = 0;
};
} // namespace

bool ByteSource::supports(const std::string &url) { return url.rfind("https://", 0) == 0; }
std::unique_ptr<ByteSource> ByteSource::create(const std::string &url, const std::vector<std::string> &, bool reduced) {
	if (url == "https://throw-create") throw std::bad_alloc();
	if (reduced) ++reduced_sources;
	else ++normal_sources;
	return std::unique_ptr<ByteSource>(new FileSource(
			(url == "https://video" || url == "https://slow-cleanup") ? video_file : url == "https://audio" ? audio_file :
			(url == "https://mux" || url == "https://slow-read" || url == "https://throw-open" || url == "https://throw-read" ||
				url == "https://throw-read-other") ? mux_file : "/nonexistent", url == "https://slow-cleanup",
			url == "https://throw-open" ? 1 : url == "https://throw-read" ? 2 :
			url == "https://throw-read-other" ? 3 : url == "https://slow-read" ? 4 : 0));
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

namespace urls { std::string for_log(const std::string &) { return "test input"; } }
namespace images { void trim_vram(size_t) {} }
Texture make_texture(int w, int h, const uint8_t *) { return Texture{1, w, h, w}; }
std::unique_ptr<VideoPlayer> create_ffmpeg_player();

static bool wait_for(VideoPlayer &player, VideoPlayer::State state, double timeout) {
	const double end = platform::now() + timeout;
	while (platform::now() < end) {
		player.update();
		if (player.state() == state) return true;
		if (player.state() == VideoPlayer::FAILED) {
			fprintf(stderr, "player failed: %s\n", player.error().c_str());
			return false;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	fprintf(stderr, "timed out waiting for state %d (got %d)\n", state, player.state());
	return false;
}

int main(int argc, char **argv) {
	if (argc != 4) return 2;
	video_file = argv[1];
	audio_file = argv[2];
	mux_file = argv[3];
	SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
	if (SDL_Init(SDL_INIT_AUDIO) != 0) return 2;
	auto player = create_ffmpeg_player();
	player->open_separate("https://video", "https://audio", {}, 0);
	if (!wait_for(*player, VideoPlayer::PLAYING, 8)) return 1;
	if (player->duration() < 9 || player->audio_tracks().empty() || reduced_sources != 2) return 3;
	double end = platform::now() + 1.5;
	while (platform::now() < end) {
		player->update();
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	if (!player->frame().valid() || player->position() < 0.4) return 4;
	player->pause();
	if (!wait_for(*player, VideoPlayer::PAUSED, 1)) return 5;
	player->seek(5);
	player->play();
	end = platform::now() + 5;
	while (platform::now() < end && player->position() < 5.3) {
		player->update();
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	if (player->state() == VideoPlayer::FAILED || player->position() < 5.3) return 6;
	if (!wait_for(*player, VideoPlayer::ENDED, 12)) return 7;
	player->open("https://mux", {}, 0);
	if (!wait_for(*player, VideoPlayer::PLAYING, 8) || player->audio_tracks().empty() || normal_sources != 1) return 8;
	player->open_separate("https://video", "https://missing", {}, 0);
	if (!wait_for(*player, VideoPlayer::FAILED, 8)) return 9;
	for (const char *url : { "https://throw-create", "https://throw-open", "https://throw-read", "https://throw-read-other" }) {
		player->open(url, {}, 0);
		if (!wait_for(*player, VideoPlayer::FAILED, 8) || player->error().empty()) return 12;
		player->open("https://mux", {}, 0);
		if (!wait_for(*player, VideoPlayer::PLAYING, 8)) return 13;
	}
	player->open("https://slow-read", {}, 0);
	end = platform::now() + 8;
	while (!blocked_read_started && platform::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(1));
	if (!blocked_read_started) return 15;
	const double before_update = platform::now();
	player->update();
	if (platform::now() - before_update > 1 || player->state() != VideoPlayer::OPENING) return 16;
	const double before_cancel = platform::now();
	player->open("https://mux", {}, 0);
	if (platform::now() - before_cancel > 1 || !wait_for(*player, VideoPlayer::PLAYING, 8)) return 17;
	player->open_separate("https://slow-cleanup", "https://missing", {}, 0);
	end = platform::now() + 8;
	while (!cleanup_started && platform::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(1));
	if (!cleanup_started) { release_cleanup = true; return 10; }
	std::atomic<bool> ui_returned{false};
	std::thread ui([&] { player->audio_tracks(); ui_returned = true; });
	end = platform::now() + 1.0;
	while (!ui_returned && platform::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(1));
	const bool responsive = ui_returned;
	release_cleanup = true;
	ui.join();
	if (!responsive) {
		fprintf(stderr, "player UI blocked during source cleanup\n");
		return 11;
	}
	player.reset();
	if (live_sources != 0) return 14;
	SDL_Quit();
	return 0;
}
