// Details for one title:
// Supports two switchable layouts:
// 1. Side-scroll layout: Standardized action menu bar, side-scrolling episode
//    selector on Screen 1 -> dedicated Episode Torrents/Streams screen on Screen 2,
//    plus "You Might Also Enjoy" recommendations row.
// 2. Classic PS4 Split Layout: Side-by-side Episodes & Streams view with quick
//    switcher to toggle between side-scroll and classic layouts anytime.
#pragma once

#include "../core/content_filter.h"
#include "../core/models.h"
#include "card.h"
#include "components.h"
#include "screen.h"

#include <memory>
#include <string>
#include <vector>

class DetailsScreen : public Screen {
public:
	struct Target {
		std::string meta_id, type, name, poster, release_info, rated;
		std::vector<std::string> images;
	};
	DetailsScreen(Fonts &fonts, Navigator &nav, const Target &target);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

private:
	struct ListState {
		int selected = 0;
		float scroll = 0;
		std::vector<float> focus; // animated per row
	};
	struct PersonChip {
		std::string name;
		std::string role;  // "Director", "Producer", "Writer", or character name
		std::string photo; // Headshot URL
		float focus = 0;
	};
	struct CreditRow {
		std::string title;
		std::vector<PersonChip> items;
		float scroll = 0.0f;
	};
	struct ActionBtn {
		std::string id;
		std::string label;
		float focus = 0;
	};

	void on_meta(const MetaItem &meta);
	void on_ratings(const RatingsInfo &info);
	void rebuild_people();
	void rebuild_recommendations();
	void rebuild_actions();
	void trigger_action(const std::string &id);
	void open_recommendation(int index);
	void load_streams(const std::string &video_id);
	void play(const StreamItem &stream, bool restart = false);
	void sync_from_player();
	void play_trailer();
	void toggle_library();
	void draw_more_modal(Renderer &r);
	void draw_playback_modal(Renderer &r);
	void draw_recommendations_modal(Renderer &r);
	void refresh_kids_guard();
	bool kids_blocked() const;
	std::string normalized_rated() const;
	void draw_kids_restricted_panel(Renderer &r, float x, float y, float w, float h);

	// Side-scroll layout update & draw helpers
	void update_android_tv(double dt, uint32_t pressed);
	void draw_android_tv(Renderer &r);
	void draw_android_tv_streams_screen(Renderer &r);

	// Classic PS4 layout update & draw helpers
	void update_classic(double dt, uint32_t pressed);
	void draw_classic(Renderer &r);

	// Playback options modal (Resume vs Restart vs Trailer)
	bool playback_modal_open_ = false;
	int playback_selected_ = 0;
	StreamItem pending_stream_;
	int64_t pending_resume_ms_ = 0;
	bool returned_from_player_ = false;
	int seen_profile_rev_ = -1;
	int seen_kids_scan_rev_ = -1;
	bool kids_unlocked_ = false;
	content_filter::Verdict kids_verdict_ = content_filter::Verdict::ALLOWED;

	// One row of a list: a title, an optional second line, greyed out if `muted`.
	struct ListRow {
		std::string line1, line2;
		bool muted = false;
		std::string badge; // optional, at the right end of line 1
		Color badge_bg;
		std::string note; // optional, muted, before the badge (e.g. the size)
	};
	void draw_list(Renderer &r, ListState &list, const std::vector<ListRow> &rows, int active, float x, float y, float w,
			float h);
	// Season selector bar & episode preview card (for TV series).
	bool has_seasons() const { return seasons_.size() > 1; }
	void rebuild_seasons();
	void set_season(int idx);
	void rebuild_season_videos();
	std::string season_label(int season_num) const;
	std::vector<float> season_widths();
	void draw_seasons(Renderer &r, float x, float y, float w);
	void draw_episode_preview(Renderer &r, const Video &ep, float x, float y, float w, float h);
	bool should_blur_episode(const Video &ep) const;

	// Add-on filter above the streams (a small tab bar): All, then each add-on
	// in the order they answered. Shown once two or more have streams.
	bool has_filter() const { return addons_.size() > 1; }
	void set_filter(int filter);
	void refilter(); // rebuilds visible_ from streams_ and filter_
	void draw_filter(Renderer &r, float x, float y, float w);
	std::vector<float> filter_widths(); // per chip

	Fonts &fonts_;
	Navigator &nav_;
	Target target_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0); // guards async callbacks

	bool has_meta_ = false;
	MetaItem meta_;
	bool has_ratings_ = false;
	RatingsInfo ratings_;
	std::string description_;
	std::string meta_error_;
	std::string video_id_;

	// Standardized side-scroll action menu bar
	std::vector<ActionBtn> actions_;
	int action_idx_ = 0;

	// Side-scroll zones & 2-screen episode->streams state
	enum AtvZone {
		ATV_ACTIONS = 0,
		ATV_SEASONS = 1,
		ATV_EPISODES = 2,
		ATV_MOVIE_FILTER = 3,
		ATV_MOVIE_STREAMS = 4,
		ATV_RECOMMENDATIONS = 5
	};
	AtvZone atv_zone_ = ATV_ACTIONS;
	bool atv_streams_page_ = false; // Screen 2 for TV shows: dedicated Episode Streams / Torrents screen
	bool atv_streams_filter_focused_ = false;
	float ep_horiz_scroll_ = 0.0f;

	// "You Might Also Enjoy" recommendations state
	std::vector<Card> recommendations_;
	int rec_selected_ = 0;
	float rec_scroll_ = 0.0f;
	bool rec_modal_open_ = false; // Used in Classic mode or quick jump

	// Classic mode top button bar (0 = See More Info, 1 = Cast & Crew, 2 = You Might Also Enjoy)
	bool more_focused_ = false;
	int classic_top_idx_ = 0;
	float more_btn_focus_ = 0.0f;
	bool more_open_ = false;
	int more_tab_ = 0; // 0 = See More Info tab, 1 = Cast & Crew tab
	bool more_tab_focused_ = false;
	float more_tab_focus_[2] = { 0.0f, 0.0f };
	std::vector<CreditRow> credit_rows_; // 4 rows: Directors, Producers, Writers, Main Cast (Top 10)
	int credit_row_idx_ = 0;
	int credit_col_idx_ = 0;

	// Seasons & filtered episodes for the selected season
	std::vector<int> seasons_;
	int season_idx_ = 0;
	std::vector<int> season_videos_; // indices into meta_.videos
	bool season_focused_ = false;
	std::vector<float> season_focus_;
	float season_scroll_ = 0;

	std::vector<StreamItem> streams_;
	std::vector<std::string> addons_;
	int filter_ = 0;           // 0 = All, else addons_[filter_ - 1]
	std::vector<int> visible_; // indices into streams_ that pass the filter
	bool filter_focused_ = false;
	std::vector<float> filter_focus_;
	float filter_scroll_ = 0;
	bool streams_loading_ = false;
	std::string streams_status_;

	ListState episodes_list_, streams_list_;
	int column_ = 1; // 0 = episodes, 1 = streams
	ui::Toast toast_;
};
