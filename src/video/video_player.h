// Video playback behind one interface:
//   video_ffmpeg.cpp   FFmpeg software decoding (default, desktop and PS4)
//   video_avplayer.cpp PS4 only: sceAvPlayer (hardware decoder, MP4/H.264)
// Frames are delivered as an RGBA texture (the PS4 has no YUV shader, so
// NV12 -> RGBA happens on a CPU thread).
#pragma once

#include "../render/renderer.h"

#include <memory>
#include <string>
#include <vector>

#if defined(STREMIO_PS4)
#include <cstdint>

namespace ps4_audio {
bool ensure_open();
bool output_grain(const int16_t *stereo_1024);
} // namespace ps4_audio
#endif

class VideoPlayer {
public:
	enum State { IDLE, OPENING, BUFFERING, PLAYING, PAUSED, ENDED, FAILED };

	// An audio or embedded subtitle track of the open stream.
	struct Track {
		int id = -1;         // backend's stream id
		std::string lang;    // ISO 639 code from the file, may be empty
		std::string label;   // e.g. "English · 5.1 E-AC3", "English (SDH)"
	};
	// The embedded subtitle showing now: text, or an image (PGS/DVD).
	struct Subtitle {
		std::string text;               // lines separated by '\n'
		const Texture *image = nullptr; // when bitmap
		float x = 0, y = 0, w = 0, h = 0; // image rect as fractions of the video frame
	};

	static std::unique_ptr<VideoPlayer> create();
	// The backend choice from Settings (PS4): the hardware AvPlayer instead
	// of FFmpeg. Stored as `backend=avplayer` in <data dir>/player.cfg.
	static bool hardware_selected();
	static void select_hardware(bool hardware);

	// Autoplay next episode for series (stored as `autoplay=0` or `autoplay=1` in <data dir>/player.cfg).
	static bool autoplay_selected();
	static void select_autoplay(bool enabled);
	virtual ~VideoPlayer() = default;

	// `headers`: extra HTTP request headers ("Name: value").
	virtual void open(const std::string &url, const std::vector<std::string> &headers, double start_seconds) = 0;
	virtual void open_separate(const std::string &video_url, const std::string &audio_url,
			const std::vector<std::string> &headers, double start_seconds) = 0;
	virtual void play() = 0;
	virtual void pause() = 0;
	virtual void seek(double seconds) = 0;

	// Main thread, once per frame: uploads the newest frame, advances state.
	virtual void update() = 0;

	virtual State state() const = 0;
	virtual double position() const = 0; // seconds
	virtual double duration() const = 0; // seconds, 0 if unknown
	virtual std::string error() const = 0;
	virtual const Texture &frame() const = 0; // invalid until the first frame

	// Tracks (known once playing). Selecting one refills the buffers at the
	// current position. Backends without track support keep the defaults.
	virtual std::vector<Track> audio_tracks() const { return {}; }
	virtual int audio_track() const { return -1; }
	virtual void set_audio_track(int) {}
	virtual std::vector<Track> subtitle_tracks() const { return {}; }
	virtual void set_subtitle_track(int) {} // -1 = off
	// The embedded subtitle to show now (main thread). False if none.
	virtual bool current_subtitle(Subtitle &) { return false; }
	// Volume control (0.0f = mute, 1.0f = 100% full volume)
	virtual float volume() const { return 1.0f; }
	virtual void set_volume(float /*vol*/) {}
	// Playback speed control (0.5f to 2.0f, default 1.0f)
	virtual float speed() const { return 1.0f; }
	virtual void set_speed(float /*spd*/) {}
	// Embedded MKV/MP4 chapter recap & intro boundaries (when present in the container)
	virtual bool recap_range(double &/*start_sec*/, double &/*end_sec*/) const { return false; }
	virtual bool intro_range(double &/*start_sec*/, double &/*end_sec*/) const { return false; }
	virtual double chapter_end_after(double /*pos_sec*/) const { return -1.0; }

	// What the input is doing while the player waits (torrent peers and
	// speed); empty when there's nothing to add to "Buffering…".
	virtual std::string source_status() const { return std::string(); }
};
