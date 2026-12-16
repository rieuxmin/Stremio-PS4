// Picks the video backend. FFmpeg plays everything (MKV, HEVC...) in
// software; on PS4, Settings can switch to the hardware decoder (MP4/H.264).
#include "video_player.h"

#include "../platform/platform.h"
#include "../platform/threads.h"

#if defined(STREMIO_PS4)
#include <orbis/AudioOut.h>
#include <orbis/Sysmodule.h>
#endif

std::unique_ptr<VideoPlayer> create_ffmpeg_player();
#if defined(STREMIO_PS4)
std::unique_ptr<VideoPlayer> create_avplayer_player();

namespace ps4_audio {
namespace {
threads::Mutex g_audio_mutex;
bool g_module_init = false;
bool g_init_ok = false;
int g_port = -1;
const uint32_t GRAIN = 1024;
const uint32_t RATE = 48000;

bool open_port_locked() {
	if (!g_module_init) {
		g_module_init = true;
		const int mod_rc = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_AUDIOOUT);
		const int init_rc = sceAudioOutInit();
		g_init_ok = (init_rc == 0 || (uint32_t)init_rc == 0x8026000E);
		platform::log("audio: sysmodule=0x%08X init=0x%08X ok=%d", mod_rc, init_rc, g_init_ok ? 1 : 0);
	}
	if (!g_init_ok) return false;
	if (g_port >= 0) return true;
	g_port = sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, GRAIN, RATE,
			ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
	platform::log("audio: opened persistent MAIN port -> %d (0x%08X)", g_port, (uint32_t)g_port);
	return g_port >= 0;
}
} // namespace

bool ensure_open() {
	threads::Lock lock(g_audio_mutex);
	return open_port_locked();
}

bool output_grain(const int16_t *stereo_1024) {
	if (!stereo_1024) return false;
	threads::Lock lock(g_audio_mutex);
	if (!open_port_locked()) return false;
	int rc = sceAudioOutOutput(g_port, stereo_1024);
	if (rc < 0) {
		platform::log("audio: sceAudioOutOutput failed 0x%08X on port %d; reopening", (uint32_t)rc, g_port);
		sceAudioOutClose(g_port);
		g_port = -1;
		if (open_port_locked()) {
			rc = sceAudioOutOutput(g_port, stereo_1024);
		}
	}
	return rc >= 0;
}
} // namespace ps4_audio
#endif

namespace {
const char *PLAYER_CFG = "player.cfg";

// Cleans up legacy `pro_4k=1` configs that forced `backend=avplayer` in older builds.
void migrate_legacy_pro_4k() {
	static bool checked = false;
	if (checked) return;
	checked = true;
	const std::string path = platform::data_dir() + PLAYER_CFG;
	std::string cfg;
	if (platform::read_file(path, cfg) && cfg.find("pro_4k=1") != std::string::npos) {
		const bool autoplay = (cfg.find("autoplay=0") == std::string::npos);
		if (autoplay) {
			platform::remove_file(path);
		} else {
			platform::write_file(path, "autoplay=0\n");
		}
		platform::log("player: migrated legacy pro_4k=1 config back to default FFmpeg backend");
	}
}
} // namespace

bool VideoPlayer::hardware_selected() {
	migrate_legacy_pro_4k();
	std::string cfg;
	return platform::read_file(platform::data_dir() + PLAYER_CFG, cfg) && cfg.find("backend=avplayer") != std::string::npos;
}

void VideoPlayer::select_hardware(bool hardware) {
	migrate_legacy_pro_4k();
	const std::string path = platform::data_dir() + PLAYER_CFG;
	const bool autoplay = autoplay_selected();
	std::string out;
	if (hardware) out += "backend=avplayer\n";
	if (!autoplay) out += "autoplay=0\n";
	if (out.empty()) {
		platform::remove_file(path);
	} else {
		platform::write_file(path, out);
	}
}

bool VideoPlayer::autoplay_selected() {
	migrate_legacy_pro_4k();
	std::string cfg;
	if (platform::read_file(platform::data_dir() + PLAYER_CFG, cfg)) {
		if (cfg.find("autoplay=0") != std::string::npos) return false;
	}
	return true; // Enabled by default
}

void VideoPlayer::select_autoplay(bool enabled) {
	migrate_legacy_pro_4k();
	const std::string path = platform::data_dir() + PLAYER_CFG;
	std::string cfg;
	platform::read_file(path, cfg);
	const bool hw = (cfg.find("backend=avplayer") != std::string::npos);
	std::string out;
	if (hw) out += "backend=avplayer\n";
	if (!enabled) out += "autoplay=0\n";
	if (out.empty()) {
		platform::remove_file(path);
	} else {
		platform::write_file(path, out);
	}
}

#if defined(STREMIO_PS4)
namespace {
// Wraps AvPlayer with automatic fallback to FFmpeg if a stream is MKV/WebM/Torrent
// or if AvPlayer fails or produces a black screen (no video frames after 3.5s of playback).
class AutoFallbackPlayer : public VideoPlayer {
public:
	AutoFallbackPlayer() : active_(create_avplayer_player()), using_hw_(true) {}

	void open(const std::string &url, const std::vector<std::string> &headers, double start_seconds) override {
		url_ = url;
		headers_ = headers;
		start_ = start_seconds;
		playing_since_ = 0;
		// Check if URL is clearly a non-MP4 container, HLS (.m3u8), or magnet/torrent
		std::string lower = url;
		for (char &c : lower) c = (char)tolower((unsigned char)c);
		const bool force_sw = lower.find("magnet:") == 0 || lower.find(".mkv") != std::string::npos ||
				lower.find(".webm") != std::string::npos || lower.find(".avi") != std::string::npos ||
				lower.find(".m3u8") != std::string::npos;
		if (force_sw) {
			platform::log("player: container requires FFmpeg software decoder");
			active_ = create_ffmpeg_player();
			using_hw_ = false;
		} else if (!using_hw_) {
			active_ = create_avplayer_player();
			using_hw_ = true;
		}
		active_->set_volume(vol_);
		active_->set_speed(spd_);
		active_->open(url, headers, start_seconds);
	}

	void open_separate(const std::string &video_url, const std::string &audio_url,
			const std::vector<std::string> &headers, double start_seconds) override {
		active_ = create_ffmpeg_player();
		using_hw_ = false;
		playing_since_ = 0;
		active_->set_volume(vol_);
		active_->set_speed(spd_);
		active_->open_separate(video_url, audio_url, headers, start_seconds);
	}

	void play() override { active_->play(); }
	void pause() override { active_->pause(); }
	void seek(double seconds) override { active_->seek(seconds); }

	void update() override {
		active_->update();
		if (!using_hw_) return;
		const State st = active_->state();
		if (st == PLAYING && !active_->frame().valid()) {
			if (playing_since_ == 0) playing_since_ = platform::now();
			else if (platform::now() - playing_since_ > 3.5) {
				platform::log("player: AvPlayer produced no video frames (black screen); falling back to FFmpeg");
				fallback_to_ffmpeg();
				return;
			}
		} else {
			playing_since_ = 0;
		}
		if (st == FAILED && !url_.empty()) {
			platform::log("player: AvPlayer failed (%s); falling back to FFmpeg", active_->error().c_str());
			fallback_to_ffmpeg();
		}
	}

	State state() const override { return active_->state(); }
	double position() const override { return active_->position(); }
	double duration() const override { return active_->duration(); }
	std::string error() const override { return active_->error(); }
	const Texture &frame() const override { return active_->frame(); }
	std::vector<Track> audio_tracks() const override { return active_->audio_tracks(); }
	int audio_track() const override { return active_->audio_track(); }
	void set_audio_track(int id) override { active_->set_audio_track(id); }
	std::vector<Track> subtitle_tracks() const override { return active_->subtitle_tracks(); }
	void set_subtitle_track(int id) override { active_->set_subtitle_track(id); }
	bool current_subtitle(Subtitle &sub) override { return active_->current_subtitle(sub); }
	float volume() const override { return active_->volume(); }
	void set_volume(float vol) override {
		vol_ = vol;
		active_->set_volume(vol);
	}
	float speed() const override { return active_->speed(); }
	void set_speed(float spd) override {
		spd_ = spd;
		active_->set_speed(spd);
	}
	bool intro_range(double &start_sec, double &end_sec) const override {
		return active_->intro_range(start_sec, end_sec);
	}
	double chapter_end_after(double pos_sec) const override {
		return active_->chapter_end_after(pos_sec);
	}
	std::string source_status() const override { return active_->source_status(); }

private:
	void fallback_to_ffmpeg() {
		const double pos = std::max(start_, active_->position());
		active_.reset(); // close AvPlayer and release audio port first
		active_ = create_ffmpeg_player();
		using_hw_ = false;
		playing_since_ = 0;
		active_->set_volume(vol_);
		active_->set_speed(spd_);
		active_->open(url_, headers_, pos);
	}

	std::unique_ptr<VideoPlayer> active_;
	bool using_hw_ = true;
	std::string url_;
	std::vector<std::string> headers_;
	double start_ = 0;
	double playing_since_ = 0;
	float vol_ = 1.0f;
	float spd_ = 1.0f;
};
} // namespace
#endif

std::unique_ptr<VideoPlayer> VideoPlayer::create() {
#if defined(STREMIO_PS4)
	if (hardware_selected()) {
		platform::log("player: AvPlayer hardware backend (with automatic FFmpeg fallback)");
		return std::unique_ptr<VideoPlayer>(new AutoFallbackPlayer());
	}
#endif
	platform::log("player: FFmpeg backend");
	return create_ffmpeg_player();
}
