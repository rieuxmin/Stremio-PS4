// FFmpeg video backend (desktop, and the default on PS4): software decoding
// on a thread, the audio output queue as the master clock, RGBA frames
// uploaded on the main thread. Plays what AvPlayer can't (MKV, HEVC, 10-bit,
// E-AC3...): pPlay showed the PS4's CPU keeps up with 1080p HEVC 10-bit.
//
// Network input goes through a ByteSource (RangeReader over our HTTP stack:
// curl / libSceHttp, or TorrentStream for magnet links) as a custom
// AVIOContext, the same on both platforms; FFmpeg's own network code isn't
// built for PS4.
#include "video_player.h"

#include "nv12.h"

#include "../core/languages.h"
#include "../net/byte_source.h"
#include "../net/images.h"
#include "../net/urls.h"
#include "../platform/platform.h"
#include "../platform/scope_exit.h"
#include "../platform/threads.h"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <deque>
#include <new>

#if !defined(STREMIO_PS4)
#include <SDL2/SDL.h>
#endif

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace {

// Maximum supported video width (1080p Full HD). 4K streams are filtered out
// and rejected immediately so they never waste time loading on PS4.
const int MAX_WIDTH = 1920;
const int TEXTURE_ALIGN = 32; // frame rows are padded to this many pixels (see the converter)
const size_t MAX_FRAMES = 6;
const double MAX_QUEUED_AUDIO = 1.0; // seconds
const int RATE = 48000, CHANNELS = 2;
const size_t THREAD_STACK = 1024 * 1024;
const int AVIO_BUFFER = 256 * 1024;

std::string av_error(int err) {
	char buf[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(err, buf, sizeof(buf));
	return buf;
}

// "English · 5.1 E-AC3", "Commentary (English)"... for a stream.
std::string track_label(const AVStream *st, int ordinal) {
	const AVDictionaryEntry *lang = av_dict_get(st->metadata, "language", nullptr, 0);
	const AVDictionaryEntry *title = av_dict_get(st->metadata, "title", nullptr, 0);
	std::string name = lang && lang->value[0] ? language_name(lang->value) : "";
	if (name == "Unknown") name.clear();
	std::string label = name;
	if (title && title->value[0] && name.find(title->value) == std::string::npos) {
		label = label.empty() ? title->value : label + " \xC2\xB7 " + title->value;
	}
	const AVCodecParameters *par = st->codecpar;
	std::string details;
	if (par->codec_type == AVMEDIA_TYPE_AUDIO) {
		const int ch = par->ch_layout.nb_channels;
		details = ch == 6 ? "5.1" : ch == 8 ? "7.1" : ch == 2 ? "Stereo" : ch == 1 ? "Mono" : std::to_string(ch) + " ch";
		std::string codec = avcodec_get_name(par->codec_id);
		for (char &c : codec) c = (char)toupper((unsigned char)c);
		if (codec == "EAC3") codec = "E-AC3";
		details += " " + codec;
	} else if (par->codec_id == AV_CODEC_ID_HDMV_PGS_SUBTITLE || par->codec_id == AV_CODEC_ID_DVD_SUBTITLE) {
		details = "image";
	}
	if (st->disposition & AV_DISPOSITION_FORCED) details += details.empty() ? "forced" : ", forced";
	if (st->disposition & AV_DISPOSITION_HEARING_IMPAIRED) details += details.empty() ? "SDH" : ", SDH";
	if (label.empty()) label = "Track " + std::to_string(ordinal);
	return details.empty() ? label : label + " \xC2\xB7 " + details;
}

// The text of an ASS event ("ReadOrder,Layer,Style,Name,MarginL,MarginR,
// MarginV,Effect,Text") without override tags; \N = new line.
std::string ass_text(const char *ass) {
	if (!ass) return "";
	const char *p = ass;
	for (int commas = 0; *p && commas < 8; p++) {
		if (*p == ',') commas++;
	}
	std::string out;
	for (; *p; p++) {
		if (*p == '{') {
			while (*p && *p != '}') p++;
			if (!*p) break;
		} else if (*p == '\\' && (p[1] == 'N' || p[1] == 'n')) {
			out += '\n';
			p++;
		} else if (*p == '\\' && p[1] == 'h') {
			out += ' ';
			p++;
		} else {
			out += *p;
		}
	}
	while (!out.empty() && (out.back() == '\n' || out.back() == ' ' || out.back() == '\r')) out.pop_back();
	return out;
}

// --- Audio output: 48 kHz s16 stereo, queued -------------------------------------

#if defined(STREMIO_PS4)

// sceAudioOut on its own thread: ps4_audio::output_grain blocks until the
// previous grain has played, keeping a single persistent MAIN port open.
class AudioOut {
public:
	~AudioOut() { close(); }

	bool open() {
		if (!ps4_audio::ensure_open()) return false;
		stop_ = false;
		if (!thread_.start(entry, this, 256 * 1024, "stremio_audio_out")) {
			return false;
		}
		return true;
	}

	void close() {
		stop_ = true;
		thread_.join();
		clear();
	}

	void write(const int16_t *samples, int frames) {
		threads::Lock lock(mutex_);
		ring_.insert(ring_.end(), samples, samples + (size_t)frames * CHANNELS);
	}

	double queued() {
		threads::Lock lock(mutex_);
		return (ring_.size() / CHANNELS + in_flight_) / (double)RATE;
	}

	void set_paused(bool paused) { paused_ = paused; }

	void clear() {
		threads::Lock lock(mutex_);
		ring_.clear();
	}

private:
	static const int GRAIN = 1024;

	static void *entry(void *self) {
		static_cast<AudioOut *>(self)->loop();
		return nullptr;
	}

	void loop() {
		std::vector<int16_t> grain(GRAIN * CHANNELS);
		while (!stop_) {
			bool have = false;
			{
				threads::Lock lock(mutex_);
				if (!paused_ && ring_.size() >= grain.size()) {
					std::copy(ring_.begin(), ring_.begin() + grain.size(), grain.begin());
					ring_.erase(ring_.begin(), ring_.begin() + grain.size());
					in_flight_ = GRAIN;
					have = true;
				}
			}
			if (!have) {
				usleep(4000);
				continue;
			}
			ps4_audio::output_grain(grain.data());
			threads::Lock lock(mutex_);
			in_flight_ = 0;
		}
	}

	threads::Mutex mutex_;
	std::deque<int16_t> ring_;
	int in_flight_ = 0;
	std::atomic<bool> paused_{ true }, stop_{ false };
	threads::Thread thread_;
};

#else

class AudioOut {
public:
	bool open() {
		if (!SDL_WasInit(SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
		SDL_AudioSpec want = {}, have = {};
		want.freq = RATE;
		want.format = AUDIO_S16SYS;
		want.channels = CHANNELS;
		want.samples = 1024;
		dev_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
		return dev_ != 0;
	}
	void close() {
		if (dev_) SDL_CloseAudioDevice(dev_);
		dev_ = 0;
	}
	void write(const int16_t *samples, int frames) { SDL_QueueAudio(dev_, samples, (Uint32)(frames * CHANNELS * 2)); }
	double queued() { return SDL_GetQueuedAudioSize(dev_) / (double)(RATE * CHANNELS * 2); }
	void set_paused(bool paused) { SDL_PauseAudioDevice(dev_, paused ? 1 : 0); }
	void clear() { SDL_ClearQueuedAudio(dev_); }

private:
	SDL_AudioDeviceID dev_ = 0;
};

#endif

// --- Player ---------------------------------------------------------------------------

class FfmpegPlayer : public VideoPlayer {
public:
	~FfmpegPlayer() override { close(); }

	void open(const std::string &url, const std::vector<std::string> &headers, double start) override {
		open_inputs(url, "", headers, start);
	}

	void open_separate(const std::string &video_url, const std::string &audio_url,
			const std::vector<std::string> &headers, double start) override {
		open_inputs(video_url, audio_url, headers, start);
	}

	void open_inputs(const std::string &url, const std::string &audio_url,
			const std::vector<std::string> &headers, double start) {
		close();
		state_ = OPENING;
		error_.clear();
		abort_ = false;
		eof_ = false;
		has_audio_ = false;
		has_video_ = false;
		show_next_ = true;
		duration_ = 0;
		audio_end_ = start;
		wall_pts_ = start;
		wall_running_ = false;
		want_playing_ = true;
		url_ = url;
		audio_url_ = audio_url;
		headers_ = headers;
		start_ = start;
		audio_ok_ = audio_.open();
		if (!decode_thread_.start(decode_entry, this, THREAD_STACK, "stremio_decode")) {
			if (audio_ok_) audio_.close();
			audio_ok_ = false;
			state_ = FAILED;
			error_ = "Couldn't start the player";
		}
	}

	void play() override {
		want_playing_ = true;
		if (state_ == PAUSED) {
			wall_running_ = true;
			wall_start_ = platform::now();
			if (audio_ok_) audio_.set_paused(false);
			state_ = PLAYING;
		}
	}

	void pause() override {
		want_playing_ = false;
		if (state_ == PLAYING || state_ == BUFFERING) {
			wall_pts_ = clock();
			wall_running_ = false;
			if (audio_ok_) audio_.set_paused(true);
			state_ = PAUSED;
		}
	}

	void seek(double seconds) override {
		if (state_ == IDLE || state_ == FAILED) return;
		double target = std::max(0.0, seconds);
		if (duration_ > 0) target = std::min(target, std::max(0.0, duration_.load() - 1.0));
		{
			threads::Lock lock(mutex_);
			recycle_all();
			generation_++;
			seek_target_ = target;
			seek_requested_ = true;
			eof_ = false;
			if (audio_ok_) audio_.clear();
			audio_end_ = target;
		}
		wall_pts_ = target;
		wall_start_ = platform::now();
		show_next_ = true;
	}

	void update() override {
		if (state_ == IDLE || state_ == FAILED || state_ == ENDED) return;
		if (failed_) {
			threads::Lock lock(mutex_);
			error_ = exception_ == 1 ? "Out of memory" :
					exception_ == 2 ? "Playback worker failed" : thread_error_;
			state_ = FAILED;
			return;
		}
		if (state_ == OPENING && opened_) {
			bool ready = false;
			{
				threads::Lock lock(mutex_);
				ready = !has_video_ || !frames_.empty() || eof_;
			}
			if (ready) {
				state_ = want_playing_ ? PLAYING : PAUSED;
				if (state_ == PLAYING) {
					wall_running_ = true;
					wall_start_ = platform::now();
					if (audio_ok_) audio_.set_paused(false);
				}
			}
		}
		// Present the newest frame that is due.
		bool have = false, ended = false;
		{
			threads::Lock lock(mutex_);
			const double now = clock();
			const bool has_tex = textures_[tex_idx_].valid();
			const bool show_first = (show_next_ || !has_tex) && !frames_.empty();
			if (!show_first) {
				while (frames_.size() >= 2 && frames_[1].pts <= now) {
					recycle(frames_.front());
					frames_.pop_front();
				}
			}
			// Also present if the next frame's PTS jumped > 1.0s ahead of clock (discontinuity/A-V offset)
			const bool discontinuity = !frames_.empty() && (frames_.front().pts > now + 1.0);
			if (!frames_.empty() && (show_first || discontinuity || frames_.front().pts <= now + 0.018)) {
				recycle(shown_);
				shown_ = std::move(frames_.front());
				frames_.pop_front();
				if (show_next_ || !has_tex || discontinuity) {
					show_next_ = false;
					if (wall_running_) {
						wall_pts_ = shown_.pts;
						wall_start_ = platform::now();
					}
					if (discontinuity && has_audio_) {
						audio_end_ = shown_.pts + const_cast<AudioOut &>(audio_).queued();
					}
				}
				have = true;
			}
			const bool audio_drained = !has_audio_ || audio_.queued() < 0.03;
			ended = state_ == PLAYING && eof_ && frames_.empty() && audio_drained;
		}
		if (have) upload(shown_);
		if (ended) state_ = ENDED;
	}

	State state() const override { return state_; }
	double position() const override { return std::max(0.0, clock()); }
	double duration() const override { return duration_; }
	std::string error() const override { return error_; }
	const Texture &frame() const override { return textures_[tex_idx_]; }
	float volume() const override { return volume_.load(); }
	void set_volume(float vol) override { volume_ = std::clamp(vol, 0.0f, 1.0f); }
	float speed() const override { return speed_.load(); }
	void set_speed(float spd) override {
		const float clamped = std::clamp(spd, 0.5f, 2.0f);
		if (std::fabs(clamped - speed_.load()) < 0.01f) return;
		if (wall_running_) {
			wall_pts_ = clock();
			wall_start_ = platform::now();
		}
		speed_ = clamped;
	}
	bool recap_range(double &start_sec, double &end_sec) const override {
		threads::Lock lock(mutex_);
		if (!has_recap_chapter_) return false;
		start_sec = recap_ch_start_;
		end_sec = recap_ch_end_;
		return true;
	}
	bool intro_range(double &start_sec, double &end_sec) const override {
		threads::Lock lock(mutex_);
		if (!has_intro_chapter_) return false;
		start_sec = intro_ch_start_;
		end_sec = intro_ch_end_;
		return true;
	}
	double chapter_end_after(double pos_sec) const override {
		threads::Lock lock(mutex_);
		for (const Chapter &ch : chapters_) {
			if (pos_sec >= ch.start - 3.0 && pos_sec < ch.end - 2.0) {
				const double rem = ch.end - pos_sec;
				if (rem >= 5.0 && rem <= 90.0) return ch.end;
			}
		}
		return -1.0;
	}
	std::string source_status() const override {
		threads::Lock lock(mutex_);
		return reader_ ? reader_->status() : std::string();
	}

	std::vector<Track> audio_tracks() const override {
		threads::Lock lock(mutex_);
		return audio_tracks_;
	}
	int audio_track() const override { return audio_sel_; }
	void set_audio_track(int id) override {
		if (id == audio_sel_ || state_ == IDLE || state_ == FAILED) return;
		want_audio_ = id;
		seek(position()); // refill with the new audio from here
	}
	std::vector<Track> subtitle_tracks() const override {
		threads::Lock lock(mutex_);
		return sub_tracks_;
	}
	void set_subtitle_track(int id) override {
		if (id == sub_sel_ || state_ == IDLE || state_ == FAILED) return;
		want_sub_ = id;
		sub_sel_ = id;
		{
			threads::Lock lock(mutex_);
			cues_.clear();
		}
		// The packets around the current position were already read: read them
		// again so the new track's current line shows.
		if (id >= 0) seek(position());
	}

	bool current_subtitle(Subtitle &out) override {
		if (sub_sel_ < 0) return false;
		const double t = position();
		threads::Lock lock(mutex_);
		while (!cues_.empty() && cues_.front().end < t - 2) cues_.pop_front();
		const Cue *now = nullptr;
		for (const Cue &c : cues_) {
			if (c.start <= t && t < c.end) now = &c; // the latest one wins
		}
		if (!now) return false;
		if (now->rgba.empty()) {
			out.text = now->text;
			return !out.text.empty();
		}
		if (now->id != sub_texture_cue_) {
			if (sub_texture_.valid()) glDeleteTextures(1, &sub_texture_.id);
			sub_texture_ = make_texture(now->w, now->h, now->rgba.data());
			sub_texture_cue_ = now->id;
		}
		out.image = &sub_texture_;
		out.x = now->x;
		out.y = now->y;
		out.w = now->fw;
		out.h = now->fh;
		return true;
	}

private:
	struct Cue {
		uint32_t id = 0;
		double start = 0, end = INFINITY; // INFINITY: until the next image cue
		std::string text;
		std::vector<uint8_t> rgba; // image cues
		int w = 0, h = 0;
		float x = 0, y = 0, fw = 0, fh = 0; // fractions of the video frame
	};

	struct Frame {
		double pts = 0;
		int width = 0, height = 0; // of the buffer (and texture): width padded to TEXTURE_ALIGN
		int shown_width = 0;       // of the picture
		std::vector<uint8_t> rgba;
	};

	double clock() const {
		const float spd = std::clamp(speed_.load(), 0.5f, 2.0f);
		if (has_audio_) return audio_end_ - const_cast<AudioOut &>(audio_).queued() * spd;
		return wall_running_ ? wall_pts_ + (platform::now() - wall_start_) * spd : wall_pts_.load();
	}

	// Frame buffers are reused: a 1080p frame is 8 MB. Call with mutex_ held.
	void recycle(Frame &f) {
		if (f.rgba.capacity() > 0 && pool_count_ < pool_.size()) pool_[pool_count_++] = std::move(f.rgba);
		f.rgba = std::vector<uint8_t>();
	}
	void recycle_all() {
		for (Frame &f : frames_) recycle(f);
		frames_.clear();
	}

	void upload(const Frame &f) {
		const double t0 = platform::now();
		const int next_idx = (tex_idx_ + 1) & 1;
		Texture &dst = textures_[next_idx];
		if (dst.valid() && dst.width == f.width && dst.height == f.height) {
			glBindTexture(GL_TEXTURE_2D, dst.id);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, f.width, f.height, GL_RGBA, GL_UNSIGNED_BYTE, f.rgba.data());
		} else {
			if (dst.valid()) glDeleteTextures(1, &dst.id);
			dst = make_texture(f.width, f.height, f.rgba.data());
			if (!dst.valid()) {
				images::trim_vram(0);
				dst = make_texture(f.width, f.height, f.rgba.data());
			}
		}
		dst.shown_width = f.shown_width;
		tex_idx_ = next_idx;
		glFlush();
		upload_time_ = upload_time_.load() + platform::now() - t0;
		uploads_++;
	}

	void close() {
		abort_ = true;
		{
			threads::Lock lock(mutex_);
			if (reader_) reader_->abort();
			if (audio_reader_) audio_reader_->abort();
		}
		decode_thread_.join();
		if (audio_ok_) audio_.close();
		audio_ok_ = false;
		{
			threads::Lock lock(mutex_);
			recycle_all();
			recycle(shown_);
			for (auto &buffer : pool_) std::vector<uint8_t>().swap(buffer);
			pool_count_ = 0;
		}
		for (int i = 0; i < 2; i++) {
			if (textures_[i].valid()) {
				glDeleteTextures(1, &textures_[i].id);
				textures_[i] = Texture();
			}
		}
		tex_idx_ = 0;
		show_next_ = true;
		if (sub_texture_.valid()) {
			glDeleteTextures(1, &sub_texture_.id);
			sub_texture_ = Texture();
		}
		sub_texture_cue_ = 0;
		{
			threads::Lock lock(mutex_);
			cues_.clear();
			audio_tracks_.clear();
			sub_tracks_.clear();
			chapters_.clear();
			has_recap_chapter_ = false;
			recap_ch_start_ = 0;
			recap_ch_end_ = 0;
			has_intro_chapter_ = false;
			intro_ch_start_ = 0;
			intro_ch_end_ = 0;
		}
		audio_sel_ = -1;
		sub_sel_ = -1;
		want_audio_ = -2;
		want_sub_ = -2;
		opened_ = false;
		failed_ = false;
		exception_ = 0;
		state_ = IDLE;
	}

	static int interrupt(void *self) { return static_cast<FfmpegPlayer *>(self)->abort_.load(); }

	// AVIOContext callbacks over the RangeReader.
	static int avio_read(void *self, uint8_t *buf, int size) {
		FfmpegPlayer *p = static_cast<FfmpegPlayer *>(self);
		try {
			const int n = p->reader_->read(p->io_pos_, buf, size);
			if (n == 0) return AVERROR_EOF;
			if (n < 0) return p->abort_ ? AVERROR_EXIT : AVERROR(EIO);
			p->io_pos_ += n;
			return n;
		} catch (const std::bad_alloc &) {
			p->signal_exception("video read", true);
		} catch (...) {
			p->signal_exception("video read", false);
		}
		return AVERROR(EIO);
	}

	static int64_t avio_seek(void *self, int64_t offset, int whence) {
		FfmpegPlayer *p = static_cast<FfmpegPlayer *>(self);
		try {
			const int64_t size = (int64_t)p->reader_->size();
			switch (whence & ~AVSEEK_FORCE) {
				case AVSEEK_SIZE: return size;
				case SEEK_SET: p->io_pos_ = offset; break;
				case SEEK_CUR: p->io_pos_ += offset; break;
				case SEEK_END: p->io_pos_ = size + offset; break;
				default: return -1;
			}
			return p->io_pos_;
		} catch (const std::bad_alloc &) {
			p->signal_exception("video seek", true);
		} catch (...) {
			p->signal_exception("video seek", false);
		}
		return AVERROR(EIO);
	}

	static int audio_avio_read(void *self, uint8_t *buf, int size) {
		FfmpegPlayer *p = static_cast<FfmpegPlayer *>(self);
		try {
			const int n = p->audio_reader_->read(p->audio_io_pos_, buf, size);
			if (n == 0) return AVERROR_EOF;
			if (n < 0) return p->abort_ ? AVERROR_EXIT : AVERROR(EIO);
			p->audio_io_pos_ += n;
			return n;
		} catch (const std::bad_alloc &) {
			p->signal_exception("audio read", true);
		} catch (...) {
			p->signal_exception("audio read", false);
		}
		return AVERROR(EIO);
	}

	static int64_t audio_avio_seek(void *self, int64_t offset, int whence) {
		FfmpegPlayer *p = static_cast<FfmpegPlayer *>(self);
		try {
			const int64_t size = (int64_t)p->audio_reader_->size();
			switch (whence & ~AVSEEK_FORCE) {
				case AVSEEK_SIZE: return size;
				case SEEK_SET: p->audio_io_pos_ = offset; break;
				case SEEK_CUR: p->audio_io_pos_ += offset; break;
				case SEEK_END: p->audio_io_pos_ = size + offset; break;
				default: return -1;
			}
			return p->audio_io_pos_;
		} catch (const std::bad_alloc &) {
			p->signal_exception("audio seek", true);
		} catch (...) {
			p->signal_exception("audio seek", false);
		}
		return AVERROR(EIO);
	}

	void signal_exception(const char *stage, bool out_of_memory) {
		{
			threads::Lock lock(mutex_);
			size_t frame_bytes = shown_.rgba.capacity(), subtitle_bytes = 0;
			for (const Frame &frame : frames_) frame_bytes += frame.rgba.capacity();
			for (size_t i = 0; i < pool_count_; ++i) frame_bytes += pool_[i].capacity();
			for (const Cue &cue : cues_) subtitle_bytes += cue.rgba.capacity();
			platform::log("ffmpeg: %s exception during %s; frames %zu, pooled %zu, frame bytes %zu, bitmap cue bytes %zu",
					out_of_memory ? "allocation" : "worker", stage, frames_.size(), pool_count_, frame_bytes, subtitle_bytes);
		}
		if (!abort_) {
			exception_ = out_of_memory ? 1 : 2;
			failed_ = true;
		}
	}

	void fail(const std::string &message) {
		platform::log("ffmpeg: failed: %s", message.c_str());
		threads::Lock lock(mutex_);
		thread_error_ = message;
		failed_ = true;
	}

	static void *decode_entry(void *self) {
		FfmpegPlayer *p = static_cast<FfmpegPlayer *>(self);
		try {
			p->decode_loop();
		} catch (const std::bad_alloc &) {
			p->signal_exception("decode", true);
		} catch (...) {
			p->signal_exception("decode", false);
		}
		return nullptr;
	}

	void decode_loop() {
		const bool network = ByteSource::supports(url_);
		AVFormatContext *fmt = avformat_alloc_context();
		AVFormatContext *afmt = nullptr;
		AVIOContext *io = nullptr, *aio = nullptr;
		AVCodecContext *vdec = nullptr, *adec = nullptr, *sdec = nullptr;
		SwsContext *sws = nullptr;
		SwrContext *swr = nullptr;
		AVPacket *pkt = nullptr, *audio_pkt = nullptr;
		AVFrame *frame = nullptr;
		auto cleanup = util::scope_exit([&] {
			sws_freeContext(sws);
			swr_free(&swr);
			{
				threads::Lock codec_lock(threads::codec_mutex());
				avcodec_free_context(&vdec);
				avcodec_free_context(&adec);
				avcodec_free_context(&sdec);
			}
			avformat_close_input(&fmt);
			avformat_close_input(&afmt);
			av_packet_free(&pkt);
			av_packet_free(&audio_pkt);
			av_frame_free(&frame);
			if (aio) {
				av_freep(&aio->buffer);
				avio_context_free(&aio);
			}
			free_io(io);
		});
		if (!fmt) {
			if (!abort_) fail("Out of memory");
			return;
		}
		fmt->interrupt_callback.callback = &FfmpegPlayer::interrupt;
		fmt->interrupt_callback.opaque = this;
		if (network) {
			{
				threads::Lock lock(mutex_);
				reader_ = ByteSource::create(url_, headers_, !audio_url_.empty());
			}
			if (abort_) {
				return;
			}
			if (!reader_->open()) {
				if (!abort_) fail(reader_->error().empty() ? "Couldn't open the stream" : reader_->error());
				return;
			}
			io_pos_ = 0;
			uint8_t *buffer = (uint8_t *)av_malloc(AVIO_BUFFER);
			io = buffer ? avio_alloc_context(buffer, AVIO_BUFFER, 0, this, avio_read, nullptr, avio_seek) : nullptr;
			if (!buffer || !io) {
				if (!io) av_freep(&buffer);
				if (!abort_) fail("Out of memory");
				return;
			}
			fmt->pb = io;
			fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
		}
		const double t_open = platform::now();
		platform::log("ffmpeg: opening container");
		int err = avformat_open_input(&fmt, url_.c_str(), nullptr, nullptr);
		if (err < 0) {
			if (!abort_) fail("Couldn't open the stream: " + av_error(err));
			return;
		}
		platform::log("ffmpeg: container opened in %.1f s; probing tracks", platform::now() - t_open);
		pkt = av_packet_alloc();
		audio_pkt = av_packet_alloc();
		frame = av_frame_alloc();
		if (!pkt || !audio_pkt || !frame) {
			if (!abort_) fail("Out of memory");
			return;
		}
		double offset = 0, skip_until = start_, start = start_;
		double audio_offset = 0;
		bool video_ready = false, audio_ready = false, video_eof = false, audio_eof = false;
		uint32_t gen = generation_;
		int vi = -1, ai = -1, si = -1;
		int frames_converted = 0;
		double convert_time = 0;

		auto open_decoder = [&](AVFormatContext *source, int index, AVCodecContext *&ctx) {
			if (index < 0 || index >= (int)source->nb_streams || !source->streams[index] || !source->streams[index]->codecpar) return false;
			threads::Lock codec_lock(threads::codec_mutex());
			const AVCodec *codec = avcodec_find_decoder(source->streams[index]->codecpar->codec_id);
			if (!codec) return false;
			ctx = avcodec_alloc_context3(codec);
			if (!ctx) return false;
			avcodec_parameters_to_context(ctx, source->streams[index]->codecpar);
			ctx->pkt_timebase = source->streams[index]->time_base;
#if defined(STREMIO_PS4)
			ctx->thread_count = 4;
#else
			ctx->thread_count = 0;
#endif
			ctx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
			if (avcodec_open2(ctx, codec, nullptr) < 0) {
				avcodec_free_context(&ctx);
				return false;
			}
			return true;
		};
		auto pts_of = [&](AVFormatContext *source, int index, double source_offset) {
			int64_t ts = frame->best_effort_timestamp != AV_NOPTS_VALUE ? frame->best_effort_timestamp : frame->pts;
			if (ts == AV_NOPTS_VALUE) ts = frame->pkt_dts;
			return ts == AV_NOPTS_VALUE ? -1.0 : ts * av_q2d(source->streams[index]->time_base) - source_offset;
		};
		int consecutive_read_errs = 0;
		int audio_skip_drops = 0;
		auto do_seek = [&](double target) {
			const int64_t ts = (int64_t)((target + offset) * AV_TIME_BASE);
			avformat_seek_file(fmt, -1, INT64_MIN, ts, ts, 0);
			if (afmt) {
				const int64_t audio_ts = (int64_t)((target + audio_offset) * AV_TIME_BASE);
				avformat_seek_file(afmt, -1, INT64_MIN, audio_ts, audio_ts, 0);
				av_packet_unref(pkt);
				av_packet_unref(audio_pkt);
				video_ready = audio_ready = video_eof = audio_eof = false;
			}
			if (vdec) avcodec_flush_buffers(vdec);
			if (adec) avcodec_flush_buffers(adec);
			if (sdec) avcodec_flush_buffers(sdec);
			{
				threads::Lock lock(mutex_);
				cues_.clear();
			}
			skip_until = target;
			consecutive_read_errs = 0;
			audio_skip_drops = 0;
		};
		double last_video_pts = -1.0;
		int consecutive_drops = 0;
		auto on_video = [&]() {
			double pts = pts_of(fmt, vi, offset);
			if (pts < 0) {
				const double frame_dur = (vdec && vdec->framerate.num > 0 && vdec->framerate.den > 0)
						? av_q2d(av_inv_q(vdec->framerate))
						: 1.0 / 24.0;
				pts = last_video_pts >= 0 ? last_video_pts + frame_dur : std::max(0.0, clock());
			}
			last_video_pts = pts;
			if (pts >= 0 && pts < skip_until - 0.15) {
				// Guard against streams whose timestamps don't match seek target
				if (afmt || ++consecutive_drops < 45) return;
				skip_until = 0;
			}
			const double cur_now = clock();
			// Resync audio clock if stream has mismatched A/V start_time or timestamp discontinuity (> 2.5s)
			if (has_audio_ && state_ == PLAYING && pts >= 0 && std::fabs(pts - cur_now) > 2.5) {
				audio_end_ = pts + const_cast<AudioOut &>(audio_).queued() * std::clamp(speed_.load(), 0.5f, 2.0f);
			}
			bool queue_empty = false;
			{
				threads::Lock lock(mutex_);
				queue_empty = frames_.empty();
			}
			// Frame lag prevention: only drop a frame to catch up if we already have frames queued
			// and haven't dropped more than 2 frames in a row (never starve the display to a black screen!).
			if (state_ == PLAYING && pts >= 0 && pts < cur_now - 0.10 && !show_next_ && !queue_empty && consecutive_drops < 2) {
				consecutive_drops++;
				return;
			}
			consecutive_drops = 0;
			if (frame->width <= 0 || frame->height <= 0 || !frame->data[0]) return;
			const AVPixelFormat pf = (AVPixelFormat)frame->format;
			const bool supported_pf = (pf == AV_PIX_FMT_YUV420P || pf == AV_PIX_FMT_YUVJ420P || pf == AV_PIX_FMT_NV12 ||
					pf == AV_PIX_FMT_YUV420P10LE);
			int w = frame->width & ~1, h = frame->height & ~1;
			if (w <= 0 || h <= 0) return;
			const bool fast_half = (w > MAX_WIDTH) && supported_pf && ((w / 2) & ~1) <= MAX_WIDTH && ((w / 2) & ~1) > 0 && ((h / 2) & ~1) > 0;
			if (fast_half) {
				w = (frame->width / 2) & ~1;
				h = (frame->height / 2) & ~1;
			} else if (w > MAX_WIDTH) {
				h = (int)((int64_t)h * MAX_WIDTH / w) & ~1;
				w = MAX_WIDTH;
			}
			if (w <= 0 || h <= 0) return;
			// Common 4:2:0 formats at native or half size: our SSE2 converter (~3-4 ms on
			// PS4 vs ~25-40 ms for swscale on 10-bit).
			const bool valid_fast_planes = supported_pf && frame->linesize[0] >= frame->width && frame->linesize[1] > 0 &&
					frame->data[1] != nullptr && (pf == AV_PIX_FMT_NV12 || frame->data[2] != nullptr);
			const bool fast_full = !fast_half && w <= frame->width && (frame->width & ~1) == w && valid_fast_planes;
			const bool fast = (fast_full || (fast_half && valid_fast_planes));
			if (!fast) {
				sws = sws_getCachedContext(sws, frame->width, frame->height, pf, w, h, AV_PIX_FMT_RGBA, SWS_FAST_BILINEAR,
						nullptr, nullptr, nullptr);
				if (!sws) return;
			}
			// Rows padded to a multiple of 32 pixels: on PS4, uploading a
			// 1436-wide frame took ~50 ms, and 1.7 ms once padded to 1440
			// (Piglet has a slow path for other row widths).
			const int tw = (w + TEXTURE_ALIGN - 1) & ~(TEXTURE_ALIGN - 1);
			Frame f;
			f.pts = pts;
			f.width = tw;
			f.shown_width = w;
			f.height = h;
			{
				threads::Lock lock(mutex_);
				if (pool_count_ > 0) {
					f.rgba = std::move(pool_[--pool_count_]);
				}
			}
			f.rgba.resize((size_t)tw * h * 4);
			uint8_t *dst[4] = { f.rgba.data(), nullptr, nullptr, nullptr };
			int stride[4] = { tw * 4, 0, 0, 0 };
			const double t0 = platform::now();
			if (fast) {
				const bool bt709 = frame->colorspace == AVCOL_SPC_BT709 ||
						(frame->colorspace == AVCOL_SPC_UNSPECIFIED && frame->height >= 720);
				const bool full = frame->color_range == AVCOL_RANGE_JPEG || pf == AV_PIX_FMT_YUVJ420P;
				const size_t ys = frame->linesize[0], cs = frame->linesize[1];
				if (fast_half) {
					if (pf == AV_PIX_FMT_NV12) {
						nv12::convert_rows_half(nv12::Nv12{ frame->data[0], frame->data[1], ys, cs }, w, h, bt709, full, f.rgba.data(), tw);
					} else if (pf == AV_PIX_FMT_YUV420P10LE) {
						nv12::convert_rows_half(nv12::P10{ frame->data[0], frame->data[1], frame->data[2], ys, cs }, w, h, bt709, full,
								f.rgba.data(), tw);
					} else {
						nv12::convert_rows_half(nv12::I420{ frame->data[0], frame->data[1], frame->data[2], ys, cs }, w, h, bt709, full,
								f.rgba.data(), tw);
					}
				} else {
					if (pf == AV_PIX_FMT_NV12) {
						nv12::convert_rows(nv12::Nv12{ frame->data[0], frame->data[1], ys, cs }, w, 0, h, bt709, full, f.rgba.data(), tw);
					} else if (pf == AV_PIX_FMT_YUV420P10LE) {
						nv12::convert_rows(nv12::P10{ frame->data[0], frame->data[1], frame->data[2], ys, cs }, w, 0, h, bt709, full,
								f.rgba.data(), tw);
					} else {
						nv12::convert_rows(nv12::I420{ frame->data[0], frame->data[1], frame->data[2], ys, cs }, w, 0, h, bt709, full,
								f.rgba.data(), tw);
					}
				}
			} else {
				sws_scale(sws, frame->data, frame->linesize, 0, frame->height, dst, stride);
				// Ensure opaque alpha (0xFF) on all sws_scale pixels so GL_SRC_ALPHA never renders black
				const size_t total_px = (size_t)tw * h;
				uint32_t *px32 = reinterpret_cast<uint32_t *>(f.rgba.data());
				const __m128i alpha_mask = _mm_set1_epi32((int)0xFF000000u);
				size_t idx = 0;
				for (; idx + 4 <= total_px; idx += 4) {
					__m128i v = _mm_loadu_si128((const __m128i *)(px32 + idx));
					_mm_storeu_si128((__m128i *)(px32 + idx), _mm_or_si128(v, alpha_mask));
				}
				for (; idx < total_px; idx++) {
					px32[idx] |= 0xFF000000u;
				}
			}
			// The padding repeats each row's last pixel, so filtering at the
			// picture's right edge doesn't pull in garbage.
			if (tw > w && w > 0) {
				for (int y = 0; y < h; y++) {
					uint32_t *row = (uint32_t *)(f.rgba.data() + (size_t)y * tw * 4);
					std::fill(row + w, row + tw, row[w - 1]);
				}
			}
			convert_time += platform::now() - t0;
			if (++frames_converted % 300 == 0) {
				platform::log("ffmpeg: %d frames, avg convert %.1f ms, avg upload %.1f ms", frames_converted,
						convert_time * 1000 / frames_converted, upload_time_.load() * 1000 / std::max(1, uploads_.load()));
			}
			threads::Lock lock(mutex_);
			if (gen == generation_) {
				frames_.push_back(std::move(f));
			} else {
				recycle(f);
			}
		};
		std::vector<int16_t> audio_buf;
		int swr_rate = 0, swr_ch = 0;
		AVSampleFormat swr_fmt = AV_SAMPLE_FMT_NONE;
		AVChannelOrder swr_order = AV_CHANNEL_ORDER_UNSPEC;
		auto on_audio = [&]() {
			const double pts = pts_of(afmt ? afmt : fmt, ai, afmt ? audio_offset : offset);
			if (frame->nb_samples <= 0) return;
			const AVChannelLayout *in_layout = &frame->ch_layout;
			AVChannelLayout fallback_layout = {};
			if (in_layout->order == AV_CHANNEL_ORDER_UNSPEC || in_layout->nb_channels <= 0) {
				av_channel_layout_default(&fallback_layout, std::max(1, in_layout->nb_channels));
				in_layout = &fallback_layout;
			}
			const int in_rate = frame->sample_rate > 0 ? frame->sample_rate : RATE;
			const AVSampleFormat in_fmt = (AVSampleFormat)frame->format;
			const bool swr_mismatch = !swr || swr_rate != in_rate || swr_fmt != in_fmt ||
					swr_ch != in_layout->nb_channels || swr_order != in_layout->order;
			if (swr_mismatch) {
				swr_free(&swr);
				AVChannelLayout out = AV_CHANNEL_LAYOUT_STEREO;
				if (swr_alloc_set_opts2(&swr, &out, AV_SAMPLE_FMT_S16, RATE, in_layout,
							in_fmt, in_rate, 0, nullptr) < 0 || swr_init(swr) < 0) {
					swr_free(&swr);
					av_channel_layout_uninit(&fallback_layout);
					return;
				}
				swr_rate = in_rate;
				swr_fmt = in_fmt;
				swr_ch = in_layout->nb_channels;
				swr_order = in_layout->order;
			}
			av_channel_layout_uninit(&fallback_layout);
			const int max_out = swr_get_out_samples(swr, frame->nb_samples);
			if (max_out <= 0) return;
			audio_buf.resize((size_t)max_out * CHANNELS);
			uint8_t *out[1] = { reinterpret_cast<uint8_t *>(audio_buf.data()) };
			const int got = swr_convert(swr, out, max_out, (const uint8_t **)frame->extended_data, frame->nb_samples);
			if (got <= 0) return;
			const double base_pts = (pts >= 0.0) ? pts : audio_end_.load();
			const double end = base_pts + got / (double)RATE;
			if (pts >= 0 && end < skip_until) {
				if (afmt || ++audio_skip_drops < 64) return;
				platform::log("ffmpeg: audio skip escape at pts=%.2f skip_until=%.2f", pts, skip_until);
			}
			audio_skip_drops = 0;

			// Software volume scaling
			const float vol = volume_.load();
			if (vol < 0.999f) {
				const int32_t scale = (int32_t)(std::clamp(vol, 0.0f, 1.0f) * 32768.0f);
				for (int i = 0; i < got * CHANNELS; i++) {
					audio_buf[i] = (int16_t)(((int32_t)audio_buf[i] * scale) >> 15);
				}
			}

			// Playback speed time-scaling (0.5x .. 2.0x)
			const float spd = std::clamp(speed_.load(), 0.5f, 2.0f);
			int out_got = got;
			if (std::fabs(spd - 1.0f) > 0.01f && got > 1) {
				out_got = std::max(1, (int)std::round(got / spd));
				std::vector<int16_t> scaled((size_t)out_got * CHANNELS);
				for (int j = 0; j < out_got; j++) {
					const float src_pos = j * spd;
					const int i0 = std::min(got - 1, (int)src_pos);
					const int i1 = std::min(got - 1, i0 + 1);
					const float frac = src_pos - i0;
					for (int c = 0; c < CHANNELS; c++) {
						const float s0 = audio_buf[i0 * CHANNELS + c];
						const float s1 = audio_buf[i1 * CHANNELS + c];
						scaled[j * CHANNELS + c] = (int16_t)std::clamp((int)std::round(s0 + (s1 - s0) * frac), -32768, 32767);
					}
				}
				audio_buf.swap(scaled);
			}

			threads::Lock lock(mutex_);
			if (gen != generation_ || !audio_ok_) return;
			audio_.write(audio_buf.data(), out_got);
			audio_end_ = end;
		};
		auto on_subtitle = [&]() {
			AVSubtitle sub;
			memset(&sub, 0, sizeof(sub));
			auto free_subtitle = util::scope_exit([&] { avsubtitle_free(&sub); });
			int got = 0;
			if (avcodec_decode_subtitle2(sdec, &sub, &got, pkt) < 0 || !got) return;
			const double tb = av_q2d(fmt->streams[si]->time_base);
			double raw_pts = 0.0;
			if (sub.pts != AV_NOPTS_VALUE) {
				raw_pts = sub.pts / (double)AV_TIME_BASE;
			} else if (pkt->pts != AV_NOPTS_VALUE) {
				raw_pts = pkt->pts * tb;
			} else if (pkt->dts != AV_NOPTS_VALUE) {
				raw_pts = pkt->dts * tb;
			} else {
				raw_pts = std::max(0.0, clock());
			}
			const double pts = raw_pts - offset;
			Cue cue;
			cue.start = pts + sub.start_display_time / 1000.0;
			if (sub.end_display_time > sub.start_display_time && sub.end_display_time != UINT32_MAX) {
				cue.end = pts + sub.end_display_time / 1000.0;
			} else if (pkt->duration > 0) {
				cue.end = pts + pkt->duration * tb;
			}
			bool bitmap = false;
			int x0 = INT32_MAX, y0 = INT32_MAX, x1 = 0, y1 = 0;
			for (unsigned i = 0; i < sub.num_rects; i++) {
				const AVSubtitleRect *r = sub.rects[i];
				if (!r) continue;
				if (r->type == SUBTITLE_BITMAP && r->w > 0 && r->h > 0 && r->w <= 3840 && r->h <= 2160 && r->data[0] && r->data[1]) {
					bitmap = true;
					x0 = std::min(x0, std::max(0, r->x));
					y0 = std::min(y0, std::max(0, r->y));
					x1 = std::max(x1, std::max(0, r->x) + r->w);
					y1 = std::max(y1, std::max(0, r->y) + r->h);
				} else if (r->type == SUBTITLE_ASS || r->type == SUBTITLE_TEXT) {
					const std::string line = r->type == SUBTITLE_ASS ? (r->ass ? ass_text(r->ass) : "") : (r->text ? r->text : "");
					if (!line.empty()) cue.text += (cue.text.empty() ? "" : "\n") + line;
				}
			}
			if (bitmap && x1 > x0 && y1 > y0 && (x1 - x0) <= 3840 && (y1 - y0) <= 2160) {
				// Composite the palette images into one RGBA image.
				cue.w = x1 - x0;
				cue.h = y1 - y0;
				cue.rgba.assign((size_t)cue.w * cue.h * 4, 0);
				for (unsigned i = 0; i < sub.num_rects; i++) {
					const AVSubtitleRect *r = sub.rects[i];
					if (!r || r->type != SUBTITLE_BITMAP || r->w <= 0 || r->h <= 0 || r->linesize[0] <= 0 || !r->data[0] || !r->data[1]) continue;
					const uint32_t *pal = (const uint32_t *)r->data[1]; // 0xAARRGGBB
					const int rx = std::max(0, r->x) - x0;
					const int ry = std::max(0, r->y) - y0;
					for (int y = 0; y < r->h; y++) {
						if (ry + y < 0 || ry + y >= cue.h) continue;
						const uint8_t *src = r->data[0] + (size_t)y * r->linesize[0];
						for (int x = 0; x < r->w; x++) {
							if (rx + x < 0 || rx + x >= cue.w) continue;
							uint8_t *dst = cue.rgba.data() + ((size_t)(ry + y) * cue.w + (rx + x)) * 4;
							const uint32_t c = pal[src[x]];
							dst[0] = (uint8_t)(c >> 16);
							dst[1] = (uint8_t)(c >> 8);
							dst[2] = (uint8_t)c;
							dst[3] = (uint8_t)(c >> 24);
						}
					}
				}
				const int fw = sdec->width > 0 ? sdec->width : (vdec && vdec->width > 0 ? vdec->width : 1920);
				const int fh = sdec->height > 0 ? sdec->height : (vdec && vdec->height > 0 ? vdec->height : 1080);
				cue.x = (float)x0 / fw;
				cue.y = (float)y0 / fh;
				cue.fw = (float)cue.w / fw;
				cue.fh = (float)cue.h / fh;
			}
			const double cur_t = clock();
			threads::Lock lock(mutex_);
			if (gen != generation_) return;
			// An image cue (or an empty "clear" event) ends the open-ended one before.
			for (Cue &c : cues_) {
				if (std::isinf(c.end) && c.start < cue.start) c.end = cue.start;
			}
			while (!cues_.empty() && cues_.front().end < cur_t - 10.0) cues_.pop_front();
			while (cues_.size() >= 256) cues_.pop_front();
			if (cue.text.empty() && cue.rgba.empty()) return;
			cue.id = ++cue_ids_;
			cues_.push_back(std::move(cue));
		};
		auto open_subtitles = [&](int index) {
			threads::Lock codec_lock(threads::codec_mutex());
			avcodec_free_context(&sdec);
			si = -1;
			if (index < 0 || index >= (int)fmt->nb_streams || !fmt->streams[index] || !fmt->streams[index]->codecpar) return;
			const AVCodec *codec = avcodec_find_decoder(fmt->streams[index]->codecpar->codec_id);
			if (!codec) return;
			sdec = avcodec_alloc_context3(codec);
			if (!sdec) return;
			avcodec_parameters_to_context(sdec, fmt->streams[index]->codecpar);
			sdec->pkt_timebase = fmt->streams[index]->time_base;
			if (avcodec_open2(sdec, codec, nullptr) < 0) {
				avcodec_free_context(&sdec);
				return;
			}
			si = index;
		};
		auto drain = [&](AVCodecContext *ctx, bool video) {
			while (avcodec_receive_frame(ctx, frame) >= 0) {
				video ? on_video() : on_audio();
				av_frame_unref(frame);
			}
		};

		if ((err = avformat_find_stream_info(fmt, nullptr)) < 0) {
			if (!abort_) fail("Couldn't read the stream: " + av_error(err));
			goto done;
		}
		platform::log("ffmpeg: track probe completed in %.1f s", platform::now() - t_open);
		if (fmt->start_time != AV_NOPTS_VALUE) offset = fmt->start_time / (double)AV_TIME_BASE;
		if (fmt->duration > 0) duration_ = fmt->duration / (double)AV_TIME_BASE;
		if (!audio_url_.empty()) {
			if (!audio_ok_ || !ByteSource::supports(audio_url_)) {
				fail("Couldn't open the separate audio stream");
				goto done;
			}
			{
				threads::Lock lock(mutex_);
				audio_reader_ = ByteSource::create(audio_url_, headers_, true);
			}
			if (abort_) goto done;
			if (!audio_reader_ || !audio_reader_->open()) {
				if (!abort_) fail(audio_reader_ && !audio_reader_->error().empty()
						? audio_reader_->error() : "Couldn't open the separate audio stream");
				goto done;
			}
			audio_io_pos_ = 0;
			afmt = avformat_alloc_context();
			if (!afmt) {
				fail("Out of memory");
				goto done;
			}
			afmt->interrupt_callback.callback = &FfmpegPlayer::interrupt;
			afmt->interrupt_callback.opaque = this;
			{
				uint8_t *buffer = (uint8_t *)av_malloc(AVIO_BUFFER);
				aio = buffer ? avio_alloc_context(buffer, AVIO_BUFFER, 0, this, audio_avio_read, nullptr, audio_avio_seek) : nullptr;
				if (!aio) {
					av_freep(&buffer);
					fail("Out of memory");
					goto done;
				}
			}
			afmt->pb = aio;
			afmt->flags |= AVFMT_FLAG_CUSTOM_IO;
			err = avformat_open_input(&afmt, audio_url_.c_str(), nullptr, nullptr);
			if (err < 0) {
				if (!abort_) fail("Couldn't open the separate audio stream: " + av_error(err));
				goto done;
			}
			err = avformat_find_stream_info(afmt, nullptr);
			if (err < 0) {
				if (!abort_) fail("Couldn't read the separate audio stream: " + av_error(err));
				goto done;
			}
			if (afmt->start_time != AV_NOPTS_VALUE) audio_offset = afmt->start_time / (double)AV_TIME_BASE;
		}
		vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
		// Audio: the track marked default, else the first (FFmpeg's "best" picks
		// the most channels, e.g. a dubbed 5.1 over the original stereo).
		for (unsigned i = 0; i < (afmt ? afmt : fmt)->nb_streams; i++) {
			const AVStream *st = (afmt ? afmt : fmt)->streams[i];
			if (st->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) continue;
			if (ai < 0) ai = (int)i;
			if (st->disposition & AV_DISPOSITION_DEFAULT) {
				ai = (int)i;
				break;
			}
		}
		if (vi >= 0) {
			const int vw = fmt->streams[vi]->codecpar->width;
			const int vh = fmt->streams[vi]->codecpar->height;
			if (vw > 3840 || vh > 2160 || (vw > 0 && vh > 0 && (int64_t)vw * vh > 3840LL * 2160)) {
				fail("Video resolution exceeds 4K UHD limit on PS4");
				goto done;
			}
		}
		if (vi >= 0 && !open_decoder(fmt, vi, vdec)) {
			fail(std::string("Video codec (") + avcodec_get_name(fmt->streams[vi]->codecpar->codec_id) + ") is not supported");
			goto done;
		}
		if (ai >= 0 && !open_decoder(afmt ? afmt : fmt, ai, adec)) ai = -1;
		if ((afmt && (vi < 0 || ai < 0)) || (vi < 0 && ai < 0)) {
			fail("No playable video or audio in this stream");
			goto done;
		}
		has_video_ = vi >= 0;
		platform::log("ffmpeg: opened %s in %.1f s: %s, video %s %dx%d, audio %s %d ch, %.0f s", urls::for_log(url_).c_str(),
				platform::now() - t_open, (fmt->iformat && fmt->iformat->name) ? fmt->iformat->name : "?",
				vi >= 0 ? avcodec_get_name(vdec->codec_id) : "-",
				vi >= 0 ? vdec->width : 0, vi >= 0 ? vdec->height : 0, ai >= 0 ? avcodec_get_name(adec->codec_id) : "-",
				ai >= 0 ? adec->ch_layout.nb_channels : 0, duration_.load());
		has_audio_ = ai >= 0 && audio_ok_;
		{
			threads::Lock lock(mutex_);
			for (unsigned i = 0; i < fmt->nb_streams; i++) {
				const AVStream *st = fmt->streams[i];
				const AVDictionaryEntry *lang = av_dict_get(st->metadata, "language", nullptr, 0);
				Track t;
				t.id = (int)i;
				t.lang = lang ? lang->value : "";
				if (!afmt && st->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
					t.label = track_label(st, (int)audio_tracks_.size() + 1);
					audio_tracks_.push_back(t);
				}
				if (afmt) {
					for (unsigned i = 0; i < afmt->nb_streams; i++) {
						const AVStream *st = afmt->streams[i];
						if (st->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) continue;
						const AVDictionaryEntry *lang = av_dict_get(st->metadata, "language", nullptr, 0);
						Track t;
						t.id = (int)i;
						t.lang = lang ? lang->value : "";
						t.label = track_label(st, (int)audio_tracks_.size() + 1);
						audio_tracks_.push_back(t);
					}
				}
				if (st->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE && avcodec_find_decoder(st->codecpar->codec_id)) {
					t.label = track_label(st, (int)sub_tracks_.size() + 1);
					sub_tracks_.push_back(t);
				}
			}
			// Extract embedded MKV/MP4 chapters for exact Skip Recap & Skip Intro detection
			chapters_.clear();
			has_recap_chapter_ = false;
			has_intro_chapter_ = false;
			for (unsigned i = 0; i < fmt->nb_chapters; i++) {
				const AVChapter *ch = fmt->chapters[i];
				if (!ch) continue;
				const double tb = av_q2d(ch->time_base);
				const double cs = std::max(0.0, ch->start * tb - offset);
				const double ce = ch->end * tb - offset;
				if (ce <= cs + 2.0) continue;
				const AVDictionaryEntry *t_entry = av_dict_get(ch->metadata, "title", nullptr, 0);
				std::string ctitle = t_entry && t_entry->value ? t_entry->value : "";
				chapters_.push_back({ cs, ce, ctitle });

				std::string lower_t = ctitle;
				for (char &c : lower_t) c = (char)tolower((unsigned char)c);
				const double dur = ce - cs;
				const bool is_outro = lower_t.find("outro") != std::string::npos ||
						lower_t.find("ending") != std::string::npos ||
						lower_t.find("end credit") != std::string::npos ||
						lower_t.find("closing") != std::string::npos;
				const bool is_recap = !is_outro && (lower_t.find("recap") != std::string::npos ||
						lower_t.find("previously") != std::string::npos ||
						lower_t.find("last time") != std::string::npos ||
						lower_t.find("story so far") != std::string::npos ||
						lower_t.find("prologue") != std::string::npos ||
						lower_t.find("summary") != std::string::npos);
				if (!has_recap_chapter_ && is_recap && cs < 120.0 && dur >= 8.0 && dur <= 150.0) {
					has_recap_chapter_ = true;
					recap_ch_start_ = cs;
					recap_ch_end_ = ce;
					platform::log("ffmpeg: detected named recap chapter '%s' [%.1fs - %.1fs]",
							ctitle.c_str(), cs, ce);
				}
				if (!has_intro_chapter_ && !is_recap && cs < 480.0 && dur >= 10.0 && dur <= 120.0) {
					const bool is_intro = !is_outro && (lower_t.find("intro") != std::string::npos ||
							lower_t.find("opening") != std::string::npos ||
							lower_t == "op" || lower_t.find("op ") == 0 ||
							lower_t.find("theme") != std::string::npos ||
							lower_t.find("main title") != std::string::npos ||
							lower_t.find("title sequence") != std::string::npos ||
							lower_t.find("credits") != std::string::npos);
					if (is_intro) {
						has_intro_chapter_ = true;
						intro_ch_start_ = cs;
						intro_ch_end_ = ce;
						platform::log("ffmpeg: detected named intro chapter '%s' [%.1fs - %.1fs]",
								ctitle.c_str(), cs, ce);
					}
				}
			}
			// If chapters are numbered ("Chapter 01", "Chapter 02"...) without explicit labels,
			// detect Recap + Intro or Cold Open + Intro chapter patterns
			if (chapters_.size() >= 3) {
				const double d0 = chapters_[0].end - chapters_[0].start;
				const double d1 = chapters_[1].end - chapters_[1].start;
				const double d2 = chapters_[2].end - chapters_[2].start;
				if (!has_intro_chapter_) {
					if (chapters_[1].start >= 10.0 && chapters_[1].start <= 330.0 && d1 >= 12.0 && d1 <= 92.0) {
						has_intro_chapter_ = true;
						intro_ch_start_ = chapters_[1].start;
						intro_ch_end_ = chapters_[1].end;
						// If Chapter 0 before it is a short 12s..90s segment at 0:00 and Chapter 2 is the main episode (>120s),
						// Chapter 0 may be a Recap if there's also a Cold Open, or if Chapter 2 is the Intro:
					} else if (chapters_.size() >= 4 && chapters_[2].start >= 25.0 && chapters_[2].start <= 360.0 && d2 >= 12.0 && d2 <= 92.0) {
						has_intro_chapter_ = true;
						intro_ch_start_ = chapters_[2].start;
						intro_ch_end_ = chapters_[2].end;
						if (!has_recap_chapter_ && chapters_[0].start <= 2.0 && d0 >= 12.0 && d0 <= 105.0) {
							has_recap_chapter_ = true;
							recap_ch_start_ = chapters_[0].start;
							recap_ch_end_ = chapters_[0].end;
						}
					} else if (chapters_[0].start <= 2.0 && d0 >= 12.0 && d0 <= 92.0) {
						has_intro_chapter_ = true;
						intro_ch_start_ = chapters_[0].start;
						intro_ch_end_ = chapters_[0].end;
					}
				}
			}
		}
		audio_sel_ = ai;
		// A saved position past the end (e.g. from a longer stream of the same
		// title) would leave nothing to play: start over instead.
		if (duration_ > 0 && start > duration_ - 5) {
			platform::log("ffmpeg: resume at %.0f s is past the end (%.0f s); starting over", start, duration_.load());
			start = 0;
			skip_until = 0;
			audio_end_ = 0;
			wall_pts_ = 0;
		}
		if (start > 0) do_seek(start);
		opened_ = true;

		while (!abort_) {
			const int wa = want_audio_.exchange(-2);
			if (wa >= 0 && wa != ai) {
				{
					threads::Lock codec_lock(threads::codec_mutex());
					avcodec_free_context(&adec);
				}
				swr_free(&swr); // the new track may have another layout / rate
				ai = wa;
				if (!open_decoder(afmt ? afmt : fmt, ai, adec)) ai = -1;
				audio_sel_ = ai;
				has_audio_ = ai >= 0 && audio_ok_;
				platform::log("ffmpeg: audio track %d", ai);
			}
			const int ws = want_sub_.exchange(-2);
			if (ws != -2) {
				open_subtitles(ws);
				platform::log("ffmpeg: subtitle track %d", si);
			}
			if (seek_requested_.exchange(false)) {
				gen = generation_;
				do_seek(seek_target_);
			}
			bool full;
			{
				threads::Lock lock(mutex_);
				const double queued = audio_ok_ ? audio_.queued() : 0;
				full = frames_.size() >= MAX_FRAMES || (has_audio_ && queued >= MAX_QUEUED_AUDIO);
			}
			if (full || eof_) {
				usleep(5000);
				continue;
			}
			if (afmt) {
				if (!video_ready && !video_eof) {
					err = av_read_frame(fmt, pkt);
					if (err == AVERROR_EOF) {
						video_eof = true;
						if (vdec) { avcodec_send_packet(vdec, nullptr); drain(vdec, true); }
					} else if (err == AVERROR(EAGAIN)) {
						usleep(5000);
						continue;
					} else if (err < 0) {
						if (!abort_) fail("Video stream interrupted: " +
								(reader_ && !reader_->error().empty() ? reader_->error() : av_error(err)));
						break;
					} else {
						video_ready = true;
					}
				}
				if (!audio_ready && !audio_eof) {
					err = av_read_frame(afmt, audio_pkt);
					if (err == AVERROR_EOF) {
						audio_eof = true;
						if (adec) { avcodec_send_packet(adec, nullptr); drain(adec, false); }
					} else if (err == AVERROR(EAGAIN)) {
						usleep(5000);
						continue;
					} else if (err < 0) {
						if (!abort_) fail("Audio stream interrupted: " +
								(audio_reader_ && !audio_reader_->error().empty() ? audio_reader_->error() : av_error(err)));
						break;
					} else {
						audio_ready = true;
					}
				}
				if (!video_ready && !audio_ready) {
					eof_ = true;
					continue;
				}
				auto packet_time = [](const AVPacket *packet, const AVFormatContext *source, double source_offset) {
					const int64_t ts = packet->dts != AV_NOPTS_VALUE ? packet->dts : packet->pts;
					return ts == AV_NOPTS_VALUE ? 0.0 : ts * av_q2d(source->streams[packet->stream_index]->time_base) - source_offset;
				};
				// Interleave the two demuxers by decode time to keep A/V queues balanced.
				const bool use_video = video_ready && (!audio_ready ||
						packet_time(pkt, fmt, offset) <= packet_time(audio_pkt, afmt, audio_offset));
				AVPacket *current = use_video ? pkt : audio_pkt;
				AVCodecContext *decoder = use_video ? vdec : adec;
				const int index = use_video ? vi : ai;
				if (decoder && current->stream_index == index) {
					int sent = avcodec_send_packet(decoder, current);
					if (sent == AVERROR(EAGAIN)) {
						drain(decoder, use_video);
						sent = avcodec_send_packet(decoder, current);
					}
					if (sent >= 0) drain(decoder, use_video);
				}
				av_packet_unref(current);
				if (use_video) video_ready = false;
				else audio_ready = false;
				continue;
			}
			err = av_read_frame(fmt, pkt);
			if (err < 0) {
				if (err == AVERROR_EOF || (fmt->pb && avio_feof(fmt->pb))) {
					if (vdec) { avcodec_send_packet(vdec, nullptr); drain(vdec, true); avcodec_flush_buffers(vdec); }
					if (adec) { avcodec_send_packet(adec, nullptr); drain(adec, false); avcodec_flush_buffers(adec); }
					eof_ = true;
					continue;
				}
				if (err == AVERROR(EAGAIN)) {
					usleep(5000);
					continue;
				}
				const std::string why = reader_ ? reader_->error() : "";
				if (!abort_ && why.empty() && consecutive_read_errs < 8) {
					platform::log("ffmpeg: transient demux error (%s), retrying (%d/8)", av_error(err).c_str(), ++consecutive_read_errs);
					usleep(10000);
					continue;
				}
				if (!abort_) {
					fail("Stream interrupted: " + (why.empty() ? av_error(err) : why));
				}
				break;
			}
			consecutive_read_errs = 0;
			if (vdec && pkt->stream_index == vi) {
				int sr = avcodec_send_packet(vdec, pkt);
				if (sr == AVERROR(EAGAIN)) {
					drain(vdec, true);
					sr = avcodec_send_packet(vdec, pkt);
				}
				if (sr >= 0) drain(vdec, true);
			} else if (adec && pkt->stream_index == ai) {
				int sr = avcodec_send_packet(adec, pkt);
				if (sr == AVERROR(EAGAIN)) {
					drain(adec, false);
					sr = avcodec_send_packet(adec, pkt);
				}
				if (sr >= 0) drain(adec, false);
			} else if (sdec && pkt->stream_index == si) {
				on_subtitle();
			}
			av_packet_unref(pkt);
		}
	done:
		return;
	}

	void free_io(AVIOContext *io) {
		if (io) {
			av_freep(&io->buffer);
			avio_context_free(&io);
		}
		std::unique_ptr<ByteSource> reader, audio_reader;
		{
			threads::Lock lock(mutex_);
			reader = std::move(reader_);
			audio_reader = std::move(audio_reader_);
		}
	}

	std::atomic<State> state_{ IDLE };
	std::string error_;
	std::atomic<bool> want_playing_{ true };
	Texture textures_[2];
	int tex_idx_ = 0;
	AudioOut audio_;
	bool audio_ok_ = false;

	std::string url_;
	std::string audio_url_;
	std::vector<std::string> headers_;
	double start_ = 0;
	std::unique_ptr<ByteSource> reader_; // guarded by mutex_ for reset/abort
	std::unique_ptr<ByteSource> audio_reader_;
	int64_t io_pos_ = 0;
	int64_t audio_io_pos_ = 0;

	threads::Thread decode_thread_;
	mutable threads::Mutex mutex_;
	std::deque<Frame> frames_;
	Frame shown_;
	std::array<std::vector<uint8_t>, MAX_FRAMES + 2> pool_;
	size_t pool_count_ = 0;
	std::atomic<bool> abort_{ false }, opened_{ false }, failed_{ false }, eof_{ false }, has_audio_{ false }, has_video_{ false };
	std::atomic<int> exception_{ 0 };
	std::atomic<float> volume_{ 1.0f };
	std::atomic<float> speed_{ 1.0f };
	std::atomic<bool> seek_requested_{ false };
	std::atomic<double> seek_target_{ 0 }, duration_{ 0 }, audio_end_{ 0 };
	std::atomic<uint32_t> generation_{ 0 };
	// Tracks: lists guarded by mutex_; selections are stream indexes.
	struct Chapter {
		double start = 0;
		double end = 0;
		std::string title;
	};
	std::vector<Track> audio_tracks_, sub_tracks_;
	std::vector<Chapter> chapters_;
	bool has_recap_chapter_ = false;
	double recap_ch_start_ = 0, recap_ch_end_ = 0;
	bool has_intro_chapter_ = false;
	double intro_ch_start_ = 0, intro_ch_end_ = 0;
	std::atomic<int> audio_sel_{ -1 }, sub_sel_{ -1 };
	std::atomic<int> want_audio_{ -2 }, want_sub_{ -2 }; // -2: no change requested
	std::deque<Cue> cues_; // embedded subtitles, guarded by mutex_
	uint32_t cue_ids_ = 0, sub_texture_cue_ = 0;
	Texture sub_texture_;
	std::string thread_error_;
	bool show_next_ = true;
	// Wall clock, for media without audio.
	std::atomic<double> wall_pts_{ 0 };
	double wall_start_ = 0;
	std::atomic<bool> wall_running_{ false };
	// Timing stats.
	std::atomic<double> upload_time_{ 0 };
	std::atomic<int> uploads_{ 0 };
};

} // namespace

std::unique_ptr<VideoPlayer> create_ffmpeg_player() {
	return std::unique_ptr<VideoPlayer>(new FfmpegPlayer());
}
