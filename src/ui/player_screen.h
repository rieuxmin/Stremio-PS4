// Full-screen video player. Controls: Cross play/pause, Left/Right seek 10 s
// (presses add up), Up opens Audio & subtitles, Down shows the controls,
// Circle back. On YouTube, Down opens the related videos row.
// Watch progress is reported to Stremio (stremio-core's player
// rules) so it resumes everywhere.
//
// Subtitles come from the video itself (embedded tracks, drawn by the
// backend's cues) or from subtitle add-ons (SRT/VTT, parsed here). The
// chosen subtitle and audio languages are remembered for the next video.
#pragma once

#include "../core/models.h"
#include "../core/subtitles.h"
#include "../video/video_player.h"
#include "../youtube/youtube.h"
#include "components.h"
#include "screen.h"
#include "sponsorblock.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace player_ui {

enum class RelatedInput { UpOrBack, Left, Right, Accept };
enum class RelatedResult { Handled, Closed, Play };

struct RelatedPanel {
	bool focused = false;
	int selected = 0;
	float slide = 0;

	RelatedResult input(RelatedInput input, int count) {
		if (input == RelatedInput::UpOrBack) {
			focused = false;
			return RelatedResult::Closed;
		}
		if (count <= 0) {
			selected = 0;
			return RelatedResult::Handled;
		}
		selected = std::clamp(selected, 0, count - 1);
		if (input == RelatedInput::Left) selected = std::max(0, selected - 1);
		if (input == RelatedInput::Right) selected = std::min(count - 1, selected + 1);
		return input == RelatedInput::Accept ? RelatedResult::Play : RelatedResult::Handled;
	}

	void animate(double dt) {
		const float target = focused ? 1.0f : 0.0f;
		slide += (target - slide) * std::clamp(static_cast<float>(dt) * 10.0f, 0.0f, 1.0f);
		if (slide < 0.001f) slide = 0;
		if (slide > 0.999f) slide = 1;
	}
};

struct RelatedLayout {
	float left, top, width, height, gap, controls_shift;
	int shown, first;
};

inline float related_controls_shift(float scale, float slide) {
	return 245.0f * scale * std::clamp(slide, 0.0f, 1.0f);
}

inline float subtitle_bottom(float video_bottom, float canvas_height, float scale,
		float vertical_offset, bool controls_visible, float controls_shift) {
	float bottom = std::min(video_bottom, canvas_height) - std::max(28.0f * scale, vertical_offset);
	if (controls_visible) bottom = std::min(bottom, canvas_height - 250.0f * scale - controls_shift);
	return bottom;
}

inline RelatedLayout related_layout(float canvas_width, float canvas_height, float scale,
		float slide, int count, int selected) {
	const float left = 120.0f * scale;
	const float gap = 18.0f * scale;
	const float available = std::max(0.0f, canvas_width - 2.0f * left);
	const float width = std::min(302.0f * scale, available);
	const int shown = width > 0 ? std::max(1, std::min(5, static_cast<int>((available + gap) / (width + gap)))) : 1;
	const int first = std::max(0, std::min(selected - shown + 1, count - shown));
	slide = std::clamp(slide, 0.0f, 1.0f);
	return { left, canvas_height + 32.0f * scale - slide * 252.0f * scale,
			width, 150.0f * scale, gap, related_controls_shift(scale, slide), shown, first };
}

} // namespace player_ui

class PlayerScreen : public Screen {
public:
	struct Args {
		StreamItem stream;
		std::string external_audio_url;
		std::string meta_id, type, video_id, title, subtitle;
		bool has_meta = false;
		bool external = false;
		MetaItem meta;
		bool restart = false;
		bool is_trailer = false;
		std::vector<youtube::Video> youtube_playlist;
		int youtube_playlist_index = -1;
	};
	PlayerScreen(Fonts &fonts, Navigator &nav, const Args &args);
	~PlayerScreen() override;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
	Color backdrop() const override { return Color{ 0, 0, 0, 1 }; }
	bool prevents_idle_screensaver() const override;

private:
	// One row of the subtitles column.
	struct SubtitleOption {
		enum Kind { OFF, EMBEDDED, ADDON } kind = OFF;
		int id = -1;          // embedded: track id; add-on: index into addon_subs_
		std::string lang;     // ISO code
		std::string label, detail;
	};
	struct Column {
		int selected = 0;
		float scroll = 0;
	};

	void queue_seek(double step);
	void exit();
	void show_overlay();
	void step_volume(float delta);
	void set_volume_level(float vol);
	void draw_volume_slider(Renderer &r, float x, float y, float w, float h, bool focused);
	void step_speed(int delta);
	float current_speed() const;
	bool is_series_episode() const;
	void fetch_intro_timestamps();
	void fetch_intro_cues_if_needed();
	void fetch_sponsor_segments(bool starts_at_zero);
	void update_sponsor_skip(double position, double dt);
	void analyze_cues_for_intro(const std::vector<SubtitleCue> &cues);
	void sync_active_intro_window(double pos);
	bool is_intro_active() const;
	void skip_intro();
	void draw_skip_intro(Renderer &r);

	void rebuild_subtitle_options();
	void choose_subtitle(const SubtitleOption &option, bool remember);
	void choose_audio(int track, bool remember);
	void auto_select();
	void update_menu(uint32_t pressed);
	void draw_subtitles(Renderer &r, float vx, float vy, float vw, float vh);
	void draw_menu(Renderer &r);
	void fetch_related();
	void play_related();
	void play_youtube_video(const youtube::Video &video, int playlist_index);
	void draw_related(Renderer &r);

	Fonts &fonts_;
	Navigator &nav_;
	Args args_;
	std::unique_ptr<VideoPlayer> player_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0); // guards async callbacks
	double pending_seek_ = -1; // target while Left/Right presses are still coming
	double seek_timer_ = 0;
	double report_timer_ = 0;
	float overlay_ = 1;          // overlay opacity
	double overlay_timer_ = 0;
	bool session_ = false;
	VideoPlayer::State last_state_ = VideoPlayer::IDLE;
	ui::Toast toast_;
	std::vector<youtube::Video> related_videos_;
	std::vector<sponsorblock::Segment> sponsor_segments_;
	uint64_t sponsor_generation_ = 0;
	double sponsor_last_position_ = -1.0;
	bool sponsor_zero_start_eligible_ = false;
	std::string related_status_;
	uint64_t related_generation_ = 0;
	uint64_t related_resolve_generation_ = 0;
	player_ui::RelatedPanel related_panel_;
	bool related_resolving_ = false;

	// Volume slider & scrub acceleration state
	float volume_ = 1.0f;
	float prev_volume_ = 1.0f;
	bool volume_focused_ = false;
	int speed_idx_ = 2; // 0=0.5x, 1=0.75x, 2=1.0x, 3=1.25x, 4=1.5x, 5=2.0x
	int seek_streak_ = 0;
	double last_seek_input_time_ = 0.0;
	double saved_resume_pos_ = -1.0;
	double intro_resume_position_ = 0.0;
	bool intro_resumed_ = false;

	// Skip Recap & Skip Intro / Opening Credits state (supports both Recap and Intro in the same episode)
	struct IntroWindow {
		double start = 0.0;
		double end = 0.0;
		double score = 0.0;
		bool verified = false;
		bool is_recap = false;
		bool skipped = false;
	};
	void merge_intro_windows(const std::vector<IntroWindow> &incoming, bool from_api);
	double intro_start_ = 0.0;
	double intro_end_ = 0.0;
	double intro_duration_ = 30.0;
	bool intro_duration_known_ = false;
	bool intro_available_ = false;
	bool intro_verified_ = false;
	bool intro_is_recap_ = false;
	bool intro_from_api_ = false;
	bool chapters_adopted_ = false;
	bool intro_cues_requested_ = false;
	bool intro_skipped_ = false;
	int active_window_idx_ = -1;
	std::vector<SubtitleCue> intro_cues_;
	std::vector<IntroWindow> intro_windows_;

	// Tracks and subtitles.
	std::vector<SubtitleItem> addon_subs_;
	std::vector<SubtitleOption> sub_options_;
	std::vector<VideoPlayer::Track> audio_tracks_;
	SubtitleOption::Kind sub_kind_ = SubtitleOption::OFF;
	int sub_id_ = -1;                 // embedded track id or add-on index
	std::vector<SubtitleCue> addon_cues_;
	int addon_cues_for_ = -1;         // add-on index the cues belong to
	bool user_chose_subtitles_ = false, user_chose_audio_ = false;
	bool audio_auto_done_ = false;
	std::string pref_sub_lang_, pref_audio_lang_; // "" = none, "off" = subtitles off

	void check_next_episode();
	void trigger_autoplay(double countdown_seconds = 15.0);
	void cancel_autoplay();
	void advance_or_prompt_next_episode(bool manual_accept);
	void open_still_watching_prompt();
	void fetch_next_streams_and_play();
	void fetch_prev_streams_and_play();
	void play_next_stream(const StreamItem &stream);
	void play_episode_stream(const Video *ep, const StreamItem &stream, bool mark_current_watched);
	void draw_autoplay(Renderer &r);
	void draw_still_watching(Renderer &r);

	// The Audio & subtitles panel.
	bool menu_open_ = false;
	float menu_ = 0; // panel opacity
	int menu_column_ = 0; // 0 subtitles, 1 audio
	Column columns_[2];

	// Autoplay TV series & "Are You Still Watching?" check
	bool autoplay_enabled_ = true;
	const Video *prev_episode_ = nullptr;
	const Video *next_episode_ = nullptr;
	bool autoplay_active_ = false;
	bool autoplay_triggered_ = false;
	bool autoplay_dismissed_ = false;
	bool autoplay_manual_advance_ = false;
	double autoplay_countdown_ = 0;
	double autoplay_total_countdown_ = 15.0;
	bool autoplay_loading_ = false;
	std::vector<StreamItem> next_streams_;

	int episodes_watched_in_row_ = 0;
	bool still_watching_open_ = false;
	int still_watching_choice_ = 0; // 0 = Continue Watching, 1 = Stop Watching / Browse
	double still_watching_timer_ = 60.0;
	double still_watching_total_ = 60.0;
	bool still_watching_screensaver_fired_ = false;
};
