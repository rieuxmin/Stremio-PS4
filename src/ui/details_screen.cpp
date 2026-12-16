#include "details_screen.h"

#include "../core/profiles.h"
#include "../core/stremio.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "player_screen.h"
#include "tab_bar.h"
#include "theme.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace {

using theme::S;

const float W = 1920, H = 1080;
const float MARGIN = 120;
const theme::ScaledFloat ROW_H{ 84 }, ROW_GAP{ 10 };
const theme::ScaledFloat LISTS_TOP{ 346 };               // "Episodes" / "Streams" titles
const theme::ScaledFloat LIST_Y{ 366 };
float list_h() { return H - S(90) - LIST_Y; }
const tabs::DynamicMetric LIST_H{ list_h };
// Season & Add-on selector bars: smaller versions of the home tab bar.
const theme::ScaledFloat CHIP_H{ 46 }, BOX_PAD{ 6 };
const theme::ScaledFloat BOX_H{ 58 };
const theme::ScaledFloat FILTER_SPACE{ 68 }; // taken from the top of the list when a bar is shown
const theme::ScaledFloat EP_PREVIEW_H{ 168 };
const theme::ScaledFloat EP_PREVIEW_SPACE{ 180 }; // EP_PREVIEW_H + 12 gap
const theme::ScaledFloat EP_COL_W{ 680 };
const theme::ScaledFloat CAPS_W{ 110 };      // the L1 / R1 marks after the box

std::string clean(const std::string &text) {
	std::string out, line;
	auto flush = [&]() {
		const bool readable = std::any_of(line.begin(), line.end(), [](char ch) { return isalnum((unsigned char)ch); });
		const size_t a = line.find_first_not_of(' '), b = line.find_last_not_of(' ');
		if (readable) out += (out.empty() ? "" : "  \xC2\xB7  ") + line.substr(a, b - a + 1);
		line.clear();
	};
	size_t i = 0;
	while (i < text.size()) {
		const size_t start = i;
		const uint32_t c = next_codepoint(text, i);
		if (c >= 0x1F1E6 && c <= 0x1F1FF) {
			line += (char)('A' + (c - 0x1F1E6));
			continue;
		}
		if ((c >= 0x2600 && c <= 0x27BF) || c >= 0x1F000 || c == 0xFE0F || c == 0x200D) continue;
		if (c == '\n' || c == '\r') {
			flush();
			continue;
		}
		if (c == '\t') {
			line += ' ';
			continue;
		}
		line.append(text, start, i - start);
	}
	flush();
	return out;
}

std::string join_strings(const std::vector<std::string> &v, size_t max_items = 99) {
	std::string out;
	for (size_t i = 0; i < v.size() && i < max_items; i++) {
		if (i) out += ", ";
		out += v[i];
	}
	return out;
}

void seeders_badge(int seeders, std::string &text, Color &bg) {
	if (seeders < 0) return;
	text = std::to_string(seeders) + (seeders == 1 ? " seeder" : " seeders");
	bg = seeders >= 15 ? theme::ACCENT : seeders >= 5 ? theme::WARNING : theme::ERROR;
}

bool is_episodic_title(const std::string &target_type, bool has_meta, const MetaItem &meta) {
	if (target_type == "movie" || target_type == "tv" || target_type == "channel") return false;
	if (has_meta && (meta.type == "movie" || meta.type == "tv" || meta.type == "channel")) return false;
	if (target_type == "series" || (has_meta && meta.type == "series")) return true;
	if (has_meta && meta.videos.size() > 1) {
		for (const Video &v : meta.videos) {
			if (v.season > 0 && v.episode > 0) return true;
		}
	}
	return false;
}

} // namespace

DetailsScreen::DetailsScreen(Fonts &fonts, Navigator &nav, const Target &target)
	: fonts_(fonts), nav_(nav), target_(target) {
	seen_profile_rev_ = profiles::revision();
	Stremio &s = stremio();
	seen_kids_scan_rev_ = s.kids_scan_rev;
	if (const LibraryItem *item = s.library_item(target_.meta_id)) {
		video_id_ = item->resume_video_id();
	} else if (target_.type != "series") {
		video_id_ = target_.meta_id; // movies: the meta id is the video id
	}
	meta_.id = target_.meta_id;
	meta_.imdb_id = (target_.meta_id.compare(0, 2, "tt") == 0) ? target_.meta_id : "";
	meta_.type = target_.type;
	meta_.name = target_.name;
	meta_.poster = target_.poster;
	meta_.release_info = target_.release_info;
	meta_.rated = target_.rated;

	if (profiles::kids_mode() && !meta_.id.empty()) {
		s.queue_kids_scan({ meta_ });
	}
	refresh_kids_guard();
	rebuild_people();
	rebuild_actions();
	rebuild_recommendations();

	std::weak_ptr<int> alive = alive_;
	s.request_meta(target_.type, target_.meta_id, [this, alive](bool ok, const MetaItem &meta, const std::string &error) {
		if (alive.expired()) return;
		if (ok) on_meta(meta);
		else meta_error_ = error;
	});
	s.request_ratings(target_.meta_id, [this, alive](bool ok, const RatingsInfo &info) {
		if (alive.expired() || !ok) return;
		on_ratings(info);
	});
	if (!kids_blocked() && !video_id_.empty()) {
		load_streams(video_id_);
	} else if (kids_blocked()) {
		streams_status_ = "Restricted in Kids Mode";
	} else {
		streams_status_ = "Loading episodes\xE2\x80\xA6";
	}
	atv_zone_ = kids_blocked() ? ATV_ACTIONS : ((target_.type == "series") ? ATV_EPISODES : ATV_MOVIE_STREAMS);
}

bool DetailsScreen::kids_blocked() const {
	return profiles::kids_mode() && !kids_unlocked_ && kids_verdict_ != content_filter::Verdict::ALLOWED;
}

std::string DetailsScreen::normalized_rated() const {
	std::string out = content_filter::normalize_rating_label(meta_.rated);
	if (out.empty()) out = content_filter::normalize_rating_label(stremio().kids_rated_for(target_.meta_id));
	if (out.empty()) out = content_filter::normalize_rating_label(target_.rated);
	return out;
}

void DetailsScreen::refresh_kids_guard() {
	if (!profiles::kids_mode() || kids_unlocked_) {
		kids_verdict_ = content_filter::Verdict::ALLOWED;
	} else {
		Stremio &s = stremio();
		kids_verdict_ = content_filter::evaluate_meta(
				meta_, s.kids_rated_for(target_.meta_id), s.kids_genres_for(target_.meta_id),
				profiles::kids_max_age());
	}
	if (!kids_blocked() && !video_id_.empty() && streams_.empty() && !streams_loading_ &&
			streams_status_.find("No streams") == std::string::npos) {
		load_streams(video_id_);
	}
}

void DetailsScreen::rebuild_actions() {
	if (kids_blocked()) {
		std::vector<ActionBtn> next;
		next.push_back({ "back", "\xE2\x86\x90 Back", 0.0f });
		if (!recommendations_.empty()) {
			next.push_back({ "similar", "You Might Also Enjoy (" + std::to_string(recommendations_.size()) + ")", 0.0f });
		}
		for (size_t i = 0; i < next.size() && i < actions_.size(); i++) {
			next[i].focus = actions_[i].focus;
		}
		actions_.swap(next);
		action_idx_ = std::clamp(action_idx_, 0, std::max(0, (int)actions_.size() - 1));
		return;
	}

	const bool is_series = is_episodic_title(target_.type, has_meta_, meta_);
	const bool saved = stremio().in_library(target_.meta_id);

	std::vector<ActionBtn> next;
	if (is_series) {
		std::string ep_btn = "Episodes";
		if (const Video *v = meta_.find_video(video_id_)) {
			if (v->season > 0 || v->episode > 0) {
				ep_btn = "Streams (S" + std::to_string(v->season) + "\xC2\xB7" "E" + std::to_string(v->episode) + ")";
			}
		}
		next.push_back({ "primary", ep_btn, 0.0f });
	} else {
		next.push_back({ "primary", "Watch / Streams", 0.0f });
	}
	if (meta_.has_trailer()) {
		next.push_back({ "trailer", "\xE2\x96\xB6 Play Trailer", 0.0f });
	}
	next.push_back({ "library", saved ? "\xE2\x9C\x93 In Library" : "+ Add to Library", 0.0f });

	std::string watch_vid = video_id_;
	if (is_series && !season_videos_.empty()) {
		const int sel = std::clamp(episodes_list_.selected, 0, (int)season_videos_.size() - 1);
		watch_vid = meta_.videos[season_videos_[sel]].id;
	} else if (watch_vid.empty()) {
		watch_vid = target_.meta_id;
	}
	const bool is_w = stremio().is_watched(target_.meta_id, watch_vid);
	next.push_back({ "watched", is_w ? "\xE2\x9C\x93 Watched" : "Mark Watched", 0.0f });

	next.push_back({ "info", "See More Info", 0.0f });
	next.push_back({ "cast", "Cast & Crew", 0.0f });
	if (!recommendations_.empty()) {
		next.push_back({ "similar", "You Might Also Enjoy (" + std::to_string(recommendations_.size()) + ")", 0.0f });
	} else {
		next.push_back({ "similar", "You Might Also Enjoy", 0.0f });
	}

	for (size_t i = 0; i < next.size() && i < actions_.size(); i++) {
		next[i].focus = actions_[i].focus;
	}
	actions_.swap(next);
	action_idx_ = std::clamp(action_idx_, 0, std::max(0, (int)actions_.size() - 1));
}

bool DetailsScreen::should_blur_episode(const Video &ep) const {
	if (!theme::blur_unwatched_episodes()) return false;
	if (stremio().is_watched(target_.meta_id, ep.id)) return false;
	const LibraryItem *lib = stremio().library_item(target_.meta_id);
	if (lib && !lib->video_id.empty() && (lib->last_watched > 0 || lib->overall_time_watched > 0 || lib->time_offset > 0)) {
		const Video *wv = meta_.find_video(lib->video_id);
		if (wv && ep.season > 0 && wv->season > 0) {
			if (ep.season < wv->season) return false;
			if (ep.season == wv->season && ep.episode < wv->episode) return false;
			if (ep.season == wv->season && ep.episode == wv->episode) {
				// If user is mid-episode (time_offset > 0), show thumbnail; if queued next (0), blur it
				return lib->time_offset <= 0;
			}
			return true;
		}
	}
	// If series hasn't been watched yet, blur episode thumbnails to prevent spoilers
	return true;
}

void DetailsScreen::rebuild_recommendations() {
	std::vector<MetaItem> recs = stremio().recommendations_for(meta_);
	std::vector<Card> next;
	for (const MetaItem &m : recs) {
		Card c = Card::from_meta(m);
		if (!m.type.empty()) {
			const std::string t_lbl = (m.type == "series") ? "Series" : "Movie";
			if (c.subtitle.find(t_lbl) == std::string::npos) {
				c.subtitle = t_lbl + (c.subtitle.empty() ? "" : (" \xC2\xB7 " + c.subtitle));
			}
		}
		if (!m.imdb_rating.empty()) {
			c.badge = "IMDb " + m.imdb_rating;
		}
		next.push_back(std::move(c));
	}
	for (size_t i = 0; i < next.size() && i < recommendations_.size(); i++) {
		next[i].focus = recommendations_[i].focus;
	}
	recommendations_.swap(next);
	rec_selected_ = std::clamp(rec_selected_, 0, std::max(0, (int)recommendations_.size() - 1));
	rebuild_actions();
}

void DetailsScreen::open_recommendation(int index) {
	if (index < 0 || index >= (int)recommendations_.size()) return;
	rec_modal_open_ = false;
	open_details(recommendations_[index], fonts_, nav_);
}

void DetailsScreen::trigger_action(const std::string &id) {
	if (id == "back") {
		nav_.pop();
		return;
	}
	const bool is_series = is_episodic_title(target_.type, has_meta_, meta_);
	if (kids_blocked() && id != "similar") {
		toast_.show("Restricted in Kids Mode", true);
		return;
	}
	if (id == "primary") {
		if (is_series) {
			if (!video_id_.empty()) {
				atv_streams_page_ = true;
				atv_streams_filter_focused_ = false;
			} else {
				atv_zone_ = ATV_EPISODES;
			}
		} else {
			atv_zone_ = ATV_MOVIE_STREAMS;
		}
	} else if (id == "trailer") {
		play_trailer();
	} else if (id == "library") {
		toggle_library();
		rebuild_actions();
	} else if (id == "watched") {
		std::string watch_vid = video_id_;
		if (is_series && !season_videos_.empty()) {
			const int sel = std::clamp(episodes_list_.selected, 0, (int)season_videos_.size() - 1);
			watch_vid = meta_.videos[season_videos_[sel]].id;
		} else if (watch_vid.empty()) {
			watch_vid = target_.meta_id;
		}
		MetaItem m = meta_;
		if (m.id.empty()) m.id = target_.meta_id;
		if (m.type.empty()) m.type = target_.type;
		if (m.name.empty()) m.name = target_.name;
		if (m.poster.empty()) m.poster = target_.poster;
		const bool now_w = stremio().toggle_watched(m, watch_vid);
		rebuild_actions();
		toast_.show(now_w ? "Marked as Watched \xE2\x9C\x93" : "Marked as Unwatched");
	} else if (id == "info") {
		more_tab_ = 0;
		more_tab_focused_ = false;
		more_open_ = true;
	} else if (id == "cast") {
		more_tab_ = 1;
		more_tab_focused_ = false;
		more_open_ = true;
	} else if (id == "similar") {
		if (recommendations_.empty()) {
			toast_.show("Loading recommendations\xE2\x80\xA6");
		} else if (theme::details_layout_android_tv()) {
			atv_zone_ = ATV_RECOMMENDATIONS;
		} else {
			rec_modal_open_ = true;
		}
	} else if (id == "layout") {
		theme::toggle_details_layout();
		atv_streams_page_ = false;
		rebuild_actions();
		toast_.show(theme::details_layout_android_tv()
				? "Layout: Side-scroll"
				: "Layout: Classic split");
	}
}

void DetailsScreen::on_meta(const MetaItem &meta) {
	has_meta_ = true;
	meta_ = meta;
	if (meta_.rated.empty()) meta_.rated = target_.rated;
	if (has_ratings_) meta_.apply_ratings(ratings_);
	description_ = clean(meta_.description);
	if (!meta_.name.empty()) target_.name = meta_.name;
	if (!meta_.release_info.empty() && target_.release_info.empty()) target_.release_info = meta_.release_info;
	if (!meta_.landscape_images().empty()) target_.images = meta_.landscape_images();
	rebuild_people();

	// If the title had a non-tt ID that resolved to a tt imdb_id, fetch ratings for it
	if (!has_ratings_ && !meta_.imdb_id.empty() && meta_.imdb_id != target_.meta_id) {
		std::weak_ptr<int> alive = alive_;
		stremio().request_ratings(meta_.imdb_id, [this, alive](bool ok, const RatingsInfo &info) {
			if (alive.expired() || !ok) return;
			on_ratings(info);
		});
	}

	if (video_id_.empty()) {
		video_id_ = meta_.direct_video_id();
		if (video_id_.empty()) {
			for (const Video &v : meta_.videos) { // first regular-season episode
				if (v.season > 0) {
					video_id_ = v.id;
					break;
				}
			}
			if (video_id_.empty() && !meta_.videos.empty()) video_id_ = meta_.videos[0].id;
		}
	}

	rebuild_seasons();
	refresh_kids_guard();
	rebuild_recommendations();
	rebuild_actions();
	const bool is_series = is_episodic_title(target_.type, has_meta_, meta_);
	if (kids_blocked()) {
		atv_zone_ = ATV_ACTIONS;
	} else {
		if (is_series && streams_.empty()) column_ = 0;
		if (is_series && atv_zone_ == ATV_MOVIE_STREAMS) atv_zone_ = ATV_EPISODES;
	}
}

void DetailsScreen::rebuild_seasons() {
	seasons_.clear();
	bool has_specials = false;
	for (const Video &v : meta_.videos) {
		if (v.season <= 0) {
			has_specials = true;
		} else if (std::find(seasons_.begin(), seasons_.end(), v.season) == seasons_.end()) {
			seasons_.push_back(v.season);
		}
	}
	std::sort(seasons_.begin(), seasons_.end());
	if (has_specials) seasons_.push_back(0);
	if (seasons_.empty() && !meta_.videos.empty()) seasons_.push_back(0);

	season_idx_ = 0;
	if (const Video *cur = meta_.find_video(video_id_)) {
		const int s_num = cur->season <= 0 ? 0 : cur->season;
		for (int i = 0; i < (int)seasons_.size(); i++) {
			if (seasons_[i] == s_num) {
				season_idx_ = i;
				break;
			}
		}
	}
	rebuild_season_videos();
}

void DetailsScreen::set_season(int idx) {
	if (seasons_.empty()) return;
	const int n = (int)seasons_.size();
	idx = ((idx % n) + n) % n;
	if (idx == season_idx_) return;
	season_idx_ = idx;
	episodes_list_ = ListState();
	ep_horiz_scroll_ = 0.0f;
	rebuild_season_videos();
}

void DetailsScreen::rebuild_season_videos() {
	season_videos_.clear();
	if (seasons_.empty()) return;
	const int target_season = seasons_[season_idx_];
	for (int i = 0; i < (int)meta_.videos.size(); i++) {
		const int s_num = meta_.videos[i].season <= 0 ? 0 : meta_.videos[i].season;
		if (s_num == target_season) {
			season_videos_.push_back(i);
		}
	}
	episodes_list_.focus.assign(season_videos_.size(), 0.0f);
	episodes_list_.selected = 0;
	for (int i = 0; i < (int)season_videos_.size(); i++) {
		if (meta_.videos[season_videos_[i]].id == video_id_) {
			episodes_list_.selected = i;
			break;
		}
	}
}

std::string DetailsScreen::season_label(int season_num) const {
	if (season_num <= 0) return "Specials";
	return "Season " + std::to_string(season_num);
}

std::vector<float> DetailsScreen::season_widths() {
	std::vector<float> w;
	for (int s : seasons_) {
		w.push_back(std::max(S(116), ui::chip_width(fonts_.body, season_label(s))));
	}
	return w;
}

void DetailsScreen::on_ratings(const RatingsInfo &info) {
	has_ratings_ = true;
	ratings_ = info;
	meta_.apply_ratings(info);
	if (!meta_.description.empty()) description_ = clean(meta_.description);
	rebuild_people();
	refresh_kids_guard();
	rebuild_recommendations();
	rebuild_actions();
}

void DetailsScreen::rebuild_people() {
	std::vector<CreditRow> next(4);
	next[0].title = "Directors";
	next[1].title = "Producers";
	next[2].title = "Writers";
	next[3].title = "Main Cast (Top 10)";

	auto add_to_row = [](CreditRow &row, const std::string &name, const std::string &role, const std::string &photo, size_t limit) {
		const std::string cl = clean(name);
		if (cl.empty()) return;
		for (PersonChip &p : row.items) {
			if (p.name == cl) {
				if (p.photo.empty() && !photo.empty()) p.photo = photo;
				if (!role.empty() && (p.role.empty() || p.role == "Main Cast" || p.role == "Cast" || p.role == "Director" || p.role == "Producer" || p.role == "Writer")) {
					p.role = clean(role);
				}
				return;
			}
		}
		if (row.items.size() < limit) {
			row.items.push_back({ cl, clean(role), photo, 0.0f });
		}
	};

	for (const PersonCredit &c : meta_.director_credits) add_to_row(next[0], c.name, c.role.empty() ? "Director" : c.role, c.photo, 8);
	for (const std::string &d : meta_.directors) add_to_row(next[0], d, "Director", "", 8);

	for (const PersonCredit &c : meta_.producer_credits) add_to_row(next[1], c.name, c.role.empty() ? "Producer" : c.role, c.photo, 8);
	for (const std::string &p : meta_.producers) add_to_row(next[1], p, "Producer", "", 8);
	// If add-on metadata hasn't returned separate producers yet, surface executive/creator credits from directors/writers
	if (next[1].items.empty()) {
		for (const PersonCredit &c : meta_.director_credits) add_to_row(next[1], c.name, "Executive Producer", c.photo, 4);
		for (const PersonCredit &c : meta_.writer_credits) add_to_row(next[1], c.name, "Producer / Creator", c.photo, 4);
	}

	for (const PersonCredit &c : meta_.writer_credits) add_to_row(next[2], c.name, c.role.empty() ? "Writer" : c.role, c.photo, 8);
	for (const std::string &w : meta_.writers) add_to_row(next[2], w, "Writer", "", 8);
	if (next[2].items.empty()) {
		for (const PersonCredit &c : meta_.director_credits) add_to_row(next[2], c.name, "Story / Screenplay", c.photo, 4);
	}

	for (const PersonCredit &c : meta_.cast_credits) add_to_row(next[3], c.name, c.role.empty() ? "Main Cast" : c.role, c.photo, 10);
	for (const std::string &c : meta_.cast) add_to_row(next[3], c, "Main Cast", "", 10);

	for (size_t r = 0; r < next.size() && r < credit_rows_.size(); r++) {
		next[r].scroll = credit_rows_[r].scroll;
		for (size_t i = 0; i < next[r].items.size() && i < credit_rows_[r].items.size(); i++) {
			next[r].items[i].focus = credit_rows_[r].items[i].focus;
		}
	}
	credit_rows_.swap(next);
	credit_row_idx_ = std::clamp(credit_row_idx_, 0, (int)credit_rows_.size() - 1);
	if (!credit_rows_[credit_row_idx_].items.empty()) {
		credit_col_idx_ = std::clamp(credit_col_idx_, 0, (int)credit_rows_[credit_row_idx_].items.size() - 1);
	} else {
		for (int r = 0; r < (int)credit_rows_.size(); r++) {
			if (!credit_rows_[r].items.empty()) {
				credit_row_idx_ = r;
				credit_col_idx_ = 0;
				break;
			}
		}
	}
}

void DetailsScreen::load_streams(const std::string &video_id) {
	if (kids_blocked()) return;
	video_id_ = video_id;
	streams_.clear();
	addons_.clear();
	visible_.clear();
	filter_ = 0;
	filter_focused_ = false;
	atv_streams_filter_focused_ = false;
	filter_scroll_ = 0;
	streams_list_ = ListState();
	streams_loading_ = true;
	streams_status_ = "Finding streams\xE2\x80\xA6";
	rebuild_actions();
	std::weak_ptr<int> alive = alive_;
	const std::string requested = video_id;
	stremio().request_streams(target_.type, video_id,
			[this, alive, requested](const std::string &, std::vector<StreamItem> &streams, const std::string &) {
				if (alive.expired() || requested != video_id_) return;
				if (!streams.empty() && std::find(addons_.begin(), addons_.end(), streams[0].addon_name) == addons_.end()) {
					addons_.push_back(streams[0].addon_name);
				}
				// Playable streams first, keeping add-on order within each group.
				std::stable_partition(streams.begin(), streams.end(), [](const StreamItem &s) { return !s.playable_url().empty(); });
				const size_t playable_before = std::count_if(streams_.begin(), streams_.end(), [](const StreamItem &s) { return !s.playable_url().empty(); });
				size_t insert_at = playable_before;
				for (StreamItem &st : streams) {
					if (!st.playable_url().empty()) streams_.insert(streams_.begin() + insert_at++, st);
					else streams_.push_back(st);
				}
				streams_list_.focus.clear();
				refilter();
				if (!streams_.empty()) streams_status_.clear();
			},
			[this, alive, requested]() {
				if (alive.expired() || requested != video_id_) return;
				streams_loading_ = false;
				if (streams_.empty()) streams_status_ = "No streams found. Install a streaming add-on in Addons to watch this.";
			});
}

void DetailsScreen::set_filter(int filter) {
	if (filter == filter_) return;
	filter_ = filter;
	streams_list_ = ListState();
	refilter();
}

void DetailsScreen::refilter() {
	visible_.clear();
	const std::string *addon = filter_ > 0 && filter_ <= (int)addons_.size() ? &addons_[filter_ - 1] : nullptr;
	for (size_t i = 0; i < streams_.size(); i++) {
		if (!addon || streams_[i].addon_name == *addon) visible_.push_back((int)i);
	}
	streams_list_.focus.resize(visible_.size(), 0.0f);
	streams_list_.selected = std::max(0, std::min((int)visible_.size() - 1, streams_list_.selected));
}

std::vector<float> DetailsScreen::filter_widths() {
	std::vector<float> w;
	w.push_back(std::max(S(110), ui::chip_width(fonts_.body, "All")));
	for (const std::string &a : addons_) w.push_back(std::max(S(110), ui::chip_width(fonts_.body, clean(a))));
	return w;
}

void DetailsScreen::play(const StreamItem &stream, bool restart) {
	if (kids_blocked()) {
		toast_.show("Restricted in Kids Mode", true);
		return;
	}
	if (stream.playable_url().empty()) {
		toast_.show(stream.unsupported_reason(), true);
		return;
	}
	PlayerScreen::Args args;
	args.stream = stream;
	args.meta_id = target_.meta_id;
	args.type = !target_.type.empty() ? target_.type : meta_.type;
	args.video_id = video_id_;
	args.title = target_.name;
	args.restart = restart;
	if (has_meta_) {
		args.has_meta = true;
		args.meta = meta_;
		if (const Video *v = meta_.find_video(video_id_)) {
			if (is_episodic_title(target_.type, has_meta_, meta_)) args.subtitle = MetaItem::video_label(*v);
		}
	}
	returned_from_player_ = true;
	nav_.push(std::unique_ptr<Screen>(new PlayerScreen(fonts_, nav_, args)));
}

void DetailsScreen::sync_from_player() {
	const bool has_episodes = is_episodic_title(target_.type, has_meta_, meta_);
	if (has_episodes && has_meta_ && !meta_.videos.empty()) {
		const LibraryItem *li = stremio().library_item(target_.meta_id);
		std::string target_vid = (li && !li->video_id.empty()) ? li->video_id : video_id_;

		// If the episode recorded in library was already marked watched and has no mid-episode resume offset,
		// advance to the next unwatched episode so the user lands right where they should continue.
		if (!target_vid.empty() && stremio().is_watched(target_.meta_id, target_vid) &&
				(!li || li->time_offset <= 5000)) {
			if (const Video *next_ep = meta_.next_video(target_vid, platform::unix_time())) {
				if (!stremio().is_watched(target_.meta_id, next_ep->id)) {
					target_vid = next_ep->id;
				}
			}
		}

		if (!target_vid.empty() && meta_.find_video(target_vid)) {
			const bool ep_changed = (video_id_ != target_vid);
			video_id_ = target_vid;
			rebuild_seasons();

			// Immediately center the horizontal/vertical episode scroll on the active episode
			if (!season_videos_.empty()) {
				const float ep_card_w = S(390), ep_card_gap = S(18);
				const float view_w = W - 2 * MARGIN;
				const float max_scroll = std::max(0.0f, (int)season_videos_.size() * (ep_card_w + ep_card_gap) - ep_card_gap - view_w);
				const float target_x = episodes_list_.selected * (ep_card_w + ep_card_gap) - (view_w - ep_card_w) * 0.35f;
				ep_horiz_scroll_ = std::clamp(target_x, 0.0f, max_scroll);

				float c_view = LIST_H;
				if (has_seasons()) c_view -= FILTER_SPACE;
				c_view -= EP_PREVIEW_SPACE;
				const float max_c_scroll = std::max(0.0f, (int)season_videos_.size() * (ROW_H + ROW_GAP) - ROW_GAP - c_view);
				episodes_list_.scroll = std::clamp(episodes_list_.selected * (ROW_H + ROW_GAP) - (c_view - ROW_H) * 0.35f, 0.0f, max_c_scroll);
			}

			// Return cleanly to the Episode selector focused on the current episode
			// so the user immediately sees which episodes were watched and where they left off
			atv_streams_page_ = false;
			atv_streams_filter_focused_ = false;
			atv_zone_ = ATV_EPISODES;
			column_ = 0;
			season_focused_ = false;
			filter_focused_ = false;
			more_focused_ = false;

			if (ep_changed) {
				load_streams(video_id_);
			}
		}
	}
	rebuild_actions();
}

void DetailsScreen::play_trailer() {
	if (kids_blocked()) {
		toast_.show("Restricted in Kids Mode", true);
		return;
	}
	if (!meta_.has_trailer()) {
		toast_.show("No official trailer available for this title");
		return;
	}
	StreamItem trailer = StreamItem::create_trailer_stream(meta_);
	PlayerScreen::Args args;
	args.stream = trailer;
	args.meta_id = target_.meta_id;
	args.type = target_.type;
	args.video_id = video_id_;
	args.title = target_.name + " - Trailer";
	args.subtitle = "Official HD Trailer";
	args.is_trailer = true;
	args.restart = true;
	nav_.push(std::unique_ptr<Screen>(new PlayerScreen(fonts_, nav_, args)));
}

void DetailsScreen::draw_playback_modal(Renderer &r) {
	if (!playback_modal_open_) return;
	r.rect(0, 0, 1920, 1080, rgb(0x000000, 0.72f));

	const float modal_w = S(720), modal_h = meta_.has_trailer() ? S(390) : S(330);
	const float mx = (1920 - modal_w) / 2, my = (1080 - modal_h) / 2;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.97f, theme::PRIMARY);

	r.text(fonts_.section, "Playback Options", mx + S(36), my + S(50), theme::BASE_CONTENT);
	r.text(fonts_.small, "You were watching this title. Choose an option to continue:", mx + S(36), my + S(82), theme::BASE_CONTENT_MUTED);

	std::vector<std::string> opts;
	char res_buf[64];
	const int s = (int)(pending_resume_ms_ / 1000);
	if (s >= 3600) snprintf(res_buf, sizeof(res_buf), "Resume playing from %d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
	else snprintf(res_buf, sizeof(res_buf), "Resume playing from %d:%02d", s / 60, s % 60);
	opts.push_back(res_buf);
	opts.push_back("Start from beginning (Restart)");
	if (meta_.has_trailer()) opts.push_back("Play Official Trailer");
	opts.push_back("Cancel");

	const float btn_y = my + S(112);
	const float btn_h = S(54), btn_gap = S(10);
	for (size_t i = 0; i < opts.size(); i++) {
		const float by = btn_y + i * (btn_h + btn_gap);
		const bool focused = ((int)i == playback_selected_);
		ui::begin_focus(r, mx + S(36), by, modal_w - S(72), btn_h, theme::RADIUS_FIELD, focused ? 1.0f : 0.0f, 1.02f, theme::PRIMARY);
		r.rounded_rect(mx + S(36), by, modal_w - S(72), btn_h, theme::RADIUS_FIELD, focused ? theme::PRIMARY : theme::BASE_300);
		r.text(fonts_.body, opts[i], mx + S(60), by + btn_h / 2 + S(7), focused ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);
		ui::end_focus(r, mx + S(36), by, modal_w - S(72), btn_h, theme::RADIUS_FIELD, focused ? 1.0f : 0.0f);
	}

	ui::hints(r, fonts_.small, { { "\xC3\x97", "Select" }, { "\xE2\x97\x8B", "Cancel" } }, mx + S(36), my + modal_h - S(16));
}

void DetailsScreen::toggle_library() {
	if (kids_blocked()) {
		toast_.show("Restricted in Kids Mode", true);
		return;
	}
	Stremio &s = stremio();
	if (s.in_library(target_.meta_id)) {
		s.remove_from_library(target_.meta_id);
		toast_.show("Removed from your library");
		rebuild_actions();
		return;
	}
	MetaItem meta = meta_;
	if (!has_meta_) {
		meta.id = target_.meta_id;
		meta.type = target_.type;
		meta.name = target_.name;
		meta.poster = target_.poster;
	}
	s.add_to_library(meta);
	toast_.show("Added to your library");
	rebuild_actions();
}

void DetailsScreen::update(double dt, uint32_t pressed) {
	if (seen_profile_rev_ != profiles::revision()) {
		seen_profile_rev_ = profiles::revision();
		kids_unlocked_ = false;
		seen_kids_scan_rev_ = stremio().kids_scan_rev;
		refresh_kids_guard();
		rebuild_recommendations();
		rebuild_actions();
	} else if (stremio().kids_scan_rev != seen_kids_scan_rev_) {
		seen_kids_scan_rev_ = stremio().kids_scan_rev;
		refresh_kids_guard();
		rebuild_recommendations();
		rebuild_actions();
	}
	if (returned_from_player_) {
		returned_from_player_ = false;
		sync_from_player();
	}
	if (playback_modal_open_) {
		const int opt_count = meta_.has_trailer() ? 4 : 3;
		if (pressed & platform::BUTTON_BACK) {
			playback_modal_open_ = false;
			return;
		}
		if (pressed & platform::BUTTON_UP) {
			playback_selected_ = (playback_selected_ - 1 + opt_count) % opt_count;
		}
		if (pressed & platform::BUTTON_DOWN) {
			playback_selected_ = (playback_selected_ + 1) % opt_count;
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			if (playback_selected_ == 0) {
				playback_modal_open_ = false;
				play(pending_stream_, false);
			} else if (playback_selected_ == 1) {
				playback_modal_open_ = false;
				play(pending_stream_, true);
			} else if (playback_selected_ == 2 && meta_.has_trailer()) {
				playback_modal_open_ = false;
				play_trailer();
			} else {
				playback_modal_open_ = false;
			}
			return;
		}
		return;
	}

	if (more_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_SQUARE)) {
			more_open_ = false;
			return;
		}
		// L1 / R1 always switches between "See More Info" (0) and "Cast & Crew" (1)
		if (pressed & (platform::BUTTON_L1 | platform::BUTTON_R1)) {
			more_tab_ = (more_tab_ == 0) ? 1 : 0;
			if (more_tab_ == 0) more_tab_focused_ = true;
		}

		if (more_tab_ == 0) {
			// On "See More Info" tab: Left/Right also switches tabs for convenience
			if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) {
				more_tab_ = (more_tab_ == 0) ? 1 : 0;
				more_tab_focused_ = false;
			} else if (pressed & platform::BUTTON_ACCEPT) {
				more_tab_ = 1;
				more_tab_focused_ = false;
			}
		} else {
			// On "Cast & Crew" tab: 4 organized rows (Directors, Producers, Writers, Top 10 Main Cast)
			if (more_tab_focused_) {
				if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) {
					more_tab_ = (more_tab_ == 0) ? 1 : 0;
				} else if (pressed & (platform::BUTTON_DOWN | platform::BUTTON_ACCEPT)) {
					more_tab_focused_ = false;
				}
			} else {
				if (pressed & platform::BUTTON_UP) {
					int prev_row = credit_row_idx_ - 1;
					while (prev_row >= 0 && credit_rows_[prev_row].items.empty()) prev_row--;
					if (prev_row >= 0) {
						credit_row_idx_ = prev_row;
						credit_col_idx_ = std::min(credit_col_idx_, std::max(0, (int)credit_rows_[credit_row_idx_].items.size() - 1));
					} else {
						more_tab_focused_ = true;
					}
				} else if (pressed & platform::BUTTON_DOWN) {
					int next_row = credit_row_idx_ + 1;
					while (next_row < (int)credit_rows_.size() && credit_rows_[next_row].items.empty()) next_row++;
					if (next_row < (int)credit_rows_.size()) {
						credit_row_idx_ = next_row;
						credit_col_idx_ = std::min(credit_col_idx_, std::max(0, (int)credit_rows_[credit_row_idx_].items.size() - 1));
					}
				} else if (pressed & platform::BUTTON_LEFT) {
					if (credit_row_idx_ >= 0 && credit_row_idx_ < (int)credit_rows_.size()) {
						credit_col_idx_ = std::max(0, credit_col_idx_ - 1);
					}
				} else if (pressed & platform::BUTTON_RIGHT) {
					if (credit_row_idx_ >= 0 && credit_row_idx_ < (int)credit_rows_.size()) {
						const int n = (int)credit_rows_[credit_row_idx_].items.size();
						credit_col_idx_ = std::max(0, std::min(n - 1, credit_col_idx_ + 1));
					}
				} else if (pressed & platform::BUTTON_ACCEPT) {
					if (credit_row_idx_ >= 0 && credit_row_idx_ < (int)credit_rows_.size() &&
							credit_col_idx_ >= 0 && credit_col_idx_ < (int)credit_rows_[credit_row_idx_].items.size()) {
						const std::string person = credit_rows_[credit_row_idx_].items[credit_col_idx_].name;
						more_open_ = false;
						stremio().search_person(person);
						tabs::open(tabs::SEARCH, fonts_, nav_);
						return;
					}
				}
			}
		}

		for (int t = 0; t < 2; t++) {
			const bool tf = (more_tab_ == t) && (more_tab_ == 0 || more_tab_focused_);
			more_tab_focus_[t] = ui::approach(more_tab_focus_[t], tf ? 1.0f : 0.0f, dt);
		}
		const int visible_cols = 4;
		for (int r = 0; r < (int)credit_rows_.size(); r++) {
			CreditRow &row = credit_rows_[r];
			for (int c = 0; c < (int)row.items.size(); c++) {
				const bool f = (more_tab_ == 1 && !more_tab_focused_ && r == credit_row_idx_ && c == credit_col_idx_);
				row.items[c].focus = ui::approach(row.items[c].focus, f ? 1.0f : 0.0f, dt);
			}
			const int max_first = std::max(0, (int)row.items.size() - visible_cols);
			int first_col = std::clamp((int)std::round(row.scroll), 0, max_first);
			if (r == credit_row_idx_ && !row.items.empty()) {
				const int sel = std::clamp(credit_col_idx_, 0, (int)row.items.size() - 1);
				if (sel < first_col) first_col = sel;
				else if (sel >= first_col + visible_cols) first_col = sel - visible_cols + 1;
				first_col = std::clamp(first_col, 0, max_first);
			}
			row.scroll = (float)first_col;
		}
		toast_.update(dt);
		return;
	}

	if (rec_modal_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_SQUARE)) {
			rec_modal_open_ = false;
			return;
		}
		if (!recommendations_.empty()) {
			if (pressed & platform::BUTTON_LEFT) rec_selected_ = std::max(0, rec_selected_ - 1);
			if (pressed & platform::BUTTON_RIGHT) rec_selected_ = std::min((int)recommendations_.size() - 1, rec_selected_ + 1);
			if (pressed & platform::BUTTON_ACCEPT) {
				open_recommendation(rec_selected_);
				return;
			}
		}
		for (int i = 0; i < (int)recommendations_.size(); i++) {
			recommendations_[i].focus = ui::approach(recommendations_[i].focus, i == rec_selected_ ? 1.0f : 0.0f, dt);
		}
		const int rec_vis = 5;
		const int max_first = std::max(0, (int)recommendations_.size() - rec_vis);
		int first_idx = std::clamp((int)std::round(rec_scroll_), 0, max_first);
		if (rec_selected_ < first_idx) first_idx = rec_selected_;
		else if (rec_selected_ >= first_idx + rec_vis) first_idx = rec_selected_ - rec_vis + 1;
		rec_scroll_ = (float)std::clamp(first_idx, 0, max_first);
		toast_.update(dt);
		return;
	}

	// Quick controller shortcuts active in both layouts:
	// OPTIONS toggles between side-scroll and classic split layouts.
	if (pressed & platform::BUTTON_OPTIONS) {
		theme::toggle_details_layout();
		atv_streams_page_ = false;
		rebuild_actions();
		toast_.show(theme::details_layout_android_tv()
				? "Layout: Side-scroll"
				: "Layout: Classic split");
		return;
	}

	if (pressed & platform::BUTTON_TRIANGLE) {
		if (kids_blocked()) {
			toast_.show("Restricted in Kids Mode", true);
			return;
		}
		if (meta_.has_trailer()) {
			play_trailer();
			return;
		} else {
			toast_.show("No official trailer available for this title");
		}
	}

	if (pressed & platform::BUTTON_SQUARE) {
		if (kids_blocked()) {
			toast_.show("Restricted in Kids Mode", true);
			return;
		}
		const bool on_ep_atv = theme::details_layout_android_tv() && !atv_streams_page_ && atv_zone_ == ATV_EPISODES && !season_videos_.empty();
		const bool on_ep_classic = !theme::details_layout_android_tv() && !more_focused_ && !season_focused_ && !filter_focused_ && column_ == 0 && !season_videos_.empty();
		if (on_ep_atv || on_ep_classic) {
			const int sel = std::clamp(episodes_list_.selected, 0, (int)season_videos_.size() - 1);
			const Video &ep = meta_.videos[season_videos_[sel]];
			MetaItem m = meta_;
			if (m.id.empty()) m.id = target_.meta_id;
			if (m.type.empty()) m.type = target_.type;
			if (m.name.empty()) m.name = target_.name;
			if (m.poster.empty()) m.poster = target_.poster;
			const bool now_w = stremio().toggle_watched(m, ep.id);
			rebuild_actions();
			toast_.show(now_w ? ("Marked S" + std::to_string(ep.season) + "\xC2\xB7" "E" + std::to_string(ep.episode) + " as Watched \xE2\x9C\x93")
					: ("Marked S" + std::to_string(ep.season) + "\xC2\xB7" "E" + std::to_string(ep.episode) + " as Unwatched"));
			return;
		}
		toggle_library();
		return;
	}

	if (theme::details_layout_android_tv()) {
		update_android_tv(dt, pressed);
	} else {
		update_classic(dt, pressed);
	}
}

void DetailsScreen::update_android_tv(double dt, uint32_t pressed) {
	const bool blocked = kids_blocked();
	if (blocked) {
		atv_streams_page_ = false;
		if (atv_zone_ != ATV_ACTIONS && atv_zone_ != ATV_RECOMMENDATIONS) {
			atv_zone_ = ATV_ACTIONS;
		}
	}
	const bool has_episodes = is_episodic_title(target_.type, has_meta_, meta_);
	const int filters = (int)addons_.size() + 1;

	// --- Screen 2 (Dedicated Episode Torrents / Streams View for TV Shows) ---
	if (atv_streams_page_) {
		if (pressed & platform::BUTTON_BACK) {
			atv_streams_page_ = false;
			atv_streams_filter_focused_ = false;
			return;
		}
		if ((pressed & (platform::BUTTON_L1 | platform::BUTTON_R1)) && has_filter()) {
			const int step = (pressed & platform::BUTTON_R1) ? 1 : -1;
			set_filter((filter_ + step + filters) % filters);
		}
		// Left / Right switch to previous / next episode directly while on the Streams list
		if (!atv_streams_filter_focused_ && (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) && !season_videos_.empty()) {
			const int step = (pressed & platform::BUTTON_RIGHT) ? 1 : -1;
			const int next_ep = std::clamp(episodes_list_.selected + step, 0, (int)season_videos_.size() - 1);
			if (next_ep != episodes_list_.selected) {
				episodes_list_.selected = next_ep;
				const std::string id = meta_.videos[season_videos_[next_ep]].id;
				load_streams(id);
			}
		}

		if (atv_streams_filter_focused_) {
			if (pressed & platform::BUTTON_LEFT) set_filter( std::max(0, filter_ - 1));
			if (pressed & platform::BUTTON_RIGHT) set_filter(std::min(filters - 1, filter_ + 1));
			if (pressed & (platform::BUTTON_DOWN | platform::BUTTON_ACCEPT)) {
				atv_streams_filter_focused_ = false;
			}
		} else {
			const int count = (int)visible_.size();
			if (pressed & platform::BUTTON_UP) {
				if (streams_list_.selected > 0) {
					streams_list_.selected--;
				} else if (has_filter()) {
					atv_streams_filter_focused_ = true;
				}
			}
			if (pressed & platform::BUTTON_DOWN) {
				streams_list_.selected = std::max(0, std::min(count - 1, streams_list_.selected + 1));
			}
			if ((pressed & platform::BUTTON_ACCEPT) && count > 0) {
				const StreamItem &st = streams_[visible_[streams_list_.selected]];
				const int64_t resume_ms = stremio().get_resume_time_ms(target_.meta_id, video_id_);
				if (resume_ms > 10000) {
					pending_stream_ = st;
					pending_resume_ms_ = resume_ms;
					playback_modal_open_ = true;
					playback_selected_ = 0;
				} else {
					play(st, false);
				}
			}
		}

		for (size_t i = 0; i < streams_list_.focus.size(); i++) {
			const bool f = !atv_streams_filter_focused_ && (int)i == streams_list_.selected;
			streams_list_.focus[i] = ui::approach(streams_list_.focus[i], f ? 1.0f : 0.0f, dt);
		}
		float view = H - S(90) - S(230);
		if (has_filter()) view -= FILTER_SPACE;
		streams_list_.scroll = ui::follow(streams_list_.scroll, streams_list_.selected * (ROW_H + ROW_GAP), ROW_H, view, dt);

		filter_focus_.resize(filters, 0.0f);
		for (int i = 0; i < filters; i++) {
			filter_focus_[i] = ui::approach(filter_focus_[i], (atv_streams_filter_focused_ && i == filter_) ? 1.0f : 0.0f, dt);
		}
		if (has_filter()) {
			const std::vector<float> w = filter_widths();
			float start = 0;
			for (int i = 0; i < filter_; i++) start += w[i];
			const float sx = MARGIN + S(580) + S(40);
			const float fview = W - MARGIN - sx - CAPS_W - 2 * BOX_PAD;
			filter_scroll_ = ui::follow(filter_scroll_, start, w[filter_], fview, dt);
		}
		toast_.update(dt);
		return;
	}

	// --- Main details page ---
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}

	// L1 / R1 switch seasons (for TV Shows) or stream filter (for Movies)
	if (pressed & (platform::BUTTON_L1 | platform::BUTTON_R1)) {
		const int step = (pressed & platform::BUTTON_R1) ? 1 : -1;
		if (has_episodes && has_seasons()) {
			set_season(season_idx_ + step);
		} else if (!has_episodes && has_filter()) {
			set_filter((filter_ + step + filters) % filters);
		}
	}

	if (atv_zone_ == ATV_ACTIONS) {
		if (pressed & platform::BUTTON_LEFT) action_idx_ = std::max(0, action_idx_ - 1);
		if (pressed & platform::BUTTON_RIGHT) action_idx_ = std::min((int)actions_.size() - 1, action_idx_ + 1);
		if (pressed & platform::BUTTON_ACCEPT) {
			if (action_idx_ >= 0 && action_idx_ < (int)actions_.size()) {
				trigger_action(actions_[action_idx_].id);
			}
		}
		if (pressed & platform::BUTTON_DOWN) {
			if (blocked) {
				if (!recommendations_.empty()) atv_zone_ = ATV_RECOMMENDATIONS;
			} else if (has_episodes) {
				atv_zone_ = has_seasons() ? ATV_SEASONS : ATV_EPISODES;
			} else {
				atv_zone_ = has_filter() ? ATV_MOVIE_FILTER : ATV_MOVIE_STREAMS;
			}
		}
	} else if (atv_zone_ == ATV_SEASONS) {
		if (pressed & platform::BUTTON_UP) {
			atv_zone_ = ATV_ACTIONS;
		} else if (pressed & platform::BUTTON_LEFT) {
			set_season(season_idx_ - 1);
		} else if (pressed & platform::BUTTON_RIGHT) {
			set_season(season_idx_ + 1);
		} else if (pressed & (platform::BUTTON_DOWN | platform::BUTTON_ACCEPT)) {
			atv_zone_ = ATV_EPISODES;
		}
	} else if (atv_zone_ == ATV_EPISODES) {
		const int count = (int)season_videos_.size();
		if (pressed & platform::BUTTON_UP) {
			atv_zone_ = has_seasons() ? ATV_SEASONS : ATV_ACTIONS;
		} else if (pressed & platform::BUTTON_LEFT) {
			episodes_list_.selected = std::max(0, episodes_list_.selected - 1);
			rebuild_actions();
		} else if (pressed & platform::BUTTON_RIGHT) {
			episodes_list_.selected = std::max(0, std::min(count - 1, episodes_list_.selected + 1));
			rebuild_actions();
		} else if (pressed & platform::BUTTON_DOWN) {
			if (!recommendations_.empty()) atv_zone_ = ATV_RECOMMENDATIONS;
		} else if ((pressed & platform::BUTTON_ACCEPT) && count > 0) {
			const std::string id = meta_.videos[season_videos_[episodes_list_.selected]].id;
			if (id != video_id_ || streams_.empty()) {
				load_streams(id);
			}
			atv_streams_page_ = true;
			atv_streams_filter_focused_ = false;
		}
	} else if (atv_zone_ == ATV_MOVIE_FILTER) {
		if (pressed & platform::BUTTON_UP) {
			atv_zone_ = ATV_ACTIONS;
		} else if (pressed & platform::BUTTON_LEFT) {
			set_filter(std::max(0, filter_ - 1));
		} else if (pressed & platform::BUTTON_RIGHT) {
			set_filter(std::min(filters - 1, filter_ + 1));
		} else if (pressed & (platform::BUTTON_DOWN | platform::BUTTON_ACCEPT)) {
			atv_zone_ = ATV_MOVIE_STREAMS;
		}
	} else if (atv_zone_ == ATV_MOVIE_STREAMS) {
		const int count = (int)visible_.size();
		if (pressed & platform::BUTTON_UP) {
			if (streams_list_.selected > 0) {
				streams_list_.selected--;
			} else {
				atv_zone_ = has_filter() ? ATV_MOVIE_FILTER : ATV_ACTIONS;
			}
		} else if (pressed & platform::BUTTON_DOWN) {
			if (streams_list_.selected + 1 < count) {
				streams_list_.selected++;
			} else if (!recommendations_.empty()) {
				atv_zone_ = ATV_RECOMMENDATIONS;
			}
		} else if ((pressed & platform::BUTTON_ACCEPT) && count > 0) {
			const StreamItem &st = streams_[visible_[streams_list_.selected]];
			const int64_t resume_ms = stremio().get_resume_time_ms(target_.meta_id, video_id_);
			if (resume_ms > 10000) {
				pending_stream_ = st;
				pending_resume_ms_ = resume_ms;
				playback_modal_open_ = true;
				playback_selected_ = 0;
			} else {
				play(st, false);
			}
		}
	} else if (atv_zone_ == ATV_RECOMMENDATIONS) {
		if (pressed & platform::BUTTON_UP) {
			atv_zone_ = blocked ? ATV_ACTIONS : (has_episodes ? ATV_EPISODES : ATV_MOVIE_STREAMS);
		} else if (pressed & platform::BUTTON_LEFT) {
			rec_selected_ = std::max(0, rec_selected_ - 1);
		} else if (pressed & platform::BUTTON_RIGHT) {
			rec_selected_ = std::min(std::max(0, (int)recommendations_.size() - 1), rec_selected_ + 1);
		} else if (pressed & platform::BUTTON_ACCEPT) {
			open_recommendation(rec_selected_);
			return;
		}
	}

	// Animate action buttons
	for (int i = 0; i < (int)actions_.size(); i++) {
		const float t = (atv_zone_ == ATV_ACTIONS && i == action_idx_) ? 1.0f : 0.0f;
		actions_[i].focus = ui::approach(actions_[i].focus, t, dt);
	}

	// Animate seasons
	const int num_seasons = (int)seasons_.size();
	season_focus_.resize(num_seasons, 0.0f);
	for (int i = 0; i < num_seasons; i++) {
		season_focus_[i] = ui::approach(season_focus_[i], (atv_zone_ == ATV_SEASONS && i == season_idx_) ? 1.0f : 0.0f, dt);
	}
	if (has_seasons()) {
		const std::vector<float> w = season_widths();
		float start = 0;
		for (int i = 0; i < season_idx_ && i < (int)w.size(); i++) start += w[i];
		const float view = W - 2 * MARGIN - CAPS_W - 2 * BOX_PAD;
		if (season_idx_ < (int)w.size()) {
			season_scroll_ = ui::follow(season_scroll_, start, w[season_idx_], view, dt);
		}
	}

	// Animate horizontal episode cards
	const float ep_card_w = S(390), ep_card_gap = S(18);
	for (size_t i = 0; i < episodes_list_.focus.size(); i++) {
		const bool f = (atv_zone_ == ATV_EPISODES && (int)i == episodes_list_.selected);
		episodes_list_.focus[i] = ui::approach(episodes_list_.focus[i], f ? 1.0f : 0.0f, dt);
	}
	if (!season_videos_.empty()) {
		ep_horiz_scroll_ = ui::follow(ep_horiz_scroll_, episodes_list_.selected * (ep_card_w + ep_card_gap), ep_card_w, W - 2 * MARGIN, dt);
	}

	// Animate movie streams & filter (full-width upper/middle area above the bottom recommendations row)
	for (size_t i = 0; i < streams_list_.focus.size(); i++) {
		const bool f = (atv_zone_ == ATV_MOVIE_STREAMS && (int)i == streams_list_.selected);
		streams_list_.focus[i] = ui::approach(streams_list_.focus[i], f ? 1.0f : 0.0f, dt);
	}
	const float m_view = S(374);
	streams_list_.scroll = ui::follow(streams_list_.scroll, streams_list_.selected * (ROW_H + ROW_GAP), ROW_H, m_view, dt);

	filter_focus_.resize(filters, 0.0f);
	for (int i = 0; i < filters; i++) {
		filter_focus_[i] = ui::approach(filter_focus_[i], (atv_zone_ == ATV_MOVIE_FILTER && i == filter_) ? 1.0f : 0.0f, dt);
	}

	// Animate bottom side-scrolling recommendations row (both Movies & TV Shows)
	const float rec_w = S(280), rec_gap = S(18);
	const float rec_view = W - 2 * MARGIN;
	for (int i = 0; i < (int)recommendations_.size(); i++) {
		const bool f = (atv_zone_ == ATV_RECOMMENDATIONS && i == rec_selected_);
		recommendations_[i].focus = ui::approach(recommendations_[i].focus, f ? 1.0f : 0.0f, dt);
	}
	if (!recommendations_.empty()) {
		rec_scroll_ = ui::follow(rec_scroll_, rec_selected_ * (rec_w + rec_gap), rec_w, rec_view, dt);
	}

	toast_.update(dt);
}

void DetailsScreen::update_classic(double dt, uint32_t pressed) {
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (kids_blocked()) {
		if (more_focused_) {
			if (pressed & platform::BUTTON_LEFT) classic_top_idx_ = std::max(0, classic_top_idx_ - 1);
			if (pressed & platform::BUTTON_RIGHT) classic_top_idx_ = std::min(2, classic_top_idx_ + 1);
			if (pressed & platform::BUTTON_DOWN) more_focused_ = false;
			if (pressed & platform::BUTTON_ACCEPT) {
				if (classic_top_idx_ == 2) {
					if (!recommendations_.empty()) rec_modal_open_ = true;
					else toast_.show("No Kids-approved recommendations available");
				} else {
					nav_.pop();
				}
			}
		} else {
			if (pressed & platform::BUTTON_UP) {
				more_focused_ = true;
			} else if (pressed & platform::BUTTON_ACCEPT) {
				nav_.pop();
			}
		}
		more_btn_focus_ = ui::approach(more_btn_focus_, more_focused_ ? 1.0f : 0.0f, dt);
		toast_.update(dt);
		return;
	}

	const bool has_episodes = is_episodic_title(target_.type, has_meta_, meta_);
	if (!has_episodes) {
		column_ = 1;
		season_focused_ = false;
	}
	if (!has_seasons()) season_focused_ = false;
	const int filters = (int)addons_.size() + 1;
	if (!has_filter()) filter_focused_ = false;

	if (pressed & (platform::BUTTON_L1 | platform::BUTTON_R1)) {
		const int step = (pressed & platform::BUTTON_R1) ? 1 : -1;
		if ((column_ == 0 || season_focused_ || !has_filter()) && has_seasons()) {
			set_season(season_idx_ + step);
		} else if (has_filter()) {
			set_filter((filter_ + step + filters) % filters);
		}
	}

	if (more_focused_) {
		if (pressed & platform::BUTTON_LEFT) classic_top_idx_ = std::max(0, classic_top_idx_ - 1);
		if (pressed & platform::BUTTON_RIGHT) classic_top_idx_ = std::min(2, classic_top_idx_ + 1);
		if (pressed & platform::BUTTON_ACCEPT) {
			if (classic_top_idx_ == 0) {
				more_tab_ = 0;
				more_tab_focused_ = false;
				more_open_ = true;
			} else if (classic_top_idx_ == 1) {
				more_tab_ = 1;
				more_tab_focused_ = false;
				more_open_ = true;
			} else if (classic_top_idx_ == 2) {
				if (!recommendations_.empty()) rec_modal_open_ = true;
				else toast_.show("Loading recommendations\xE2\x80\xA6");
			}
		} else if (pressed & platform::BUTTON_DOWN) {
			more_focused_ = false;
			if (column_ == 0 && has_seasons()) season_focused_ = true;
			else if (column_ == 1 && has_filter()) filter_focused_ = true;
		}
	} else if (season_focused_) {
		if (pressed & platform::BUTTON_UP) {
			season_focused_ = false;
			more_focused_ = true;
		} else if (pressed & platform::BUTTON_LEFT) {
			set_season(season_idx_ - 1);
		} else if (pressed & platform::BUTTON_RIGHT) {
			if (season_idx_ + 1 < (int)seasons_.size()) {
				set_season(season_idx_ + 1);
			} else if (!streams_.empty()) {
				season_focused_ = false;
				column_ = 1;
				if (has_filter()) filter_focused_ = true;
			} else {
				set_season(0);
			}
		} else if (pressed & platform::BUTTON_ACCEPT) {
			set_season(season_idx_ + 1);
		} else if (pressed & platform::BUTTON_DOWN) {
			season_focused_ = false;
		}
	} else if (filter_focused_) {
		if (pressed & platform::BUTTON_UP) {
			filter_focused_ = false;
			more_focused_ = true;
		} else if (pressed & platform::BUTTON_LEFT) {
			if (filter_ > 0) set_filter(filter_ - 1);
			else if (has_episodes) {
				column_ = 0;
				filter_focused_ = false;
				season_focused_ = has_seasons();
			}
		}
		if ((pressed & platform::BUTTON_RIGHT) && filter_ < filters - 1) set_filter(filter_ + 1);
		if ((pressed & (platform::BUTTON_DOWN | platform::BUTTON_ACCEPT)) && !visible_.empty()) filter_focused_ = false;
	} else {
		ListState &list = column_ == 0 ? episodes_list_ : streams_list_;
		const int count = column_ == 0 ? (int)season_videos_.size() : (int)visible_.size();
		if (pressed & platform::BUTTON_UP) {
			if (list.selected == 0) {
				if (column_ == 0 && has_seasons()) season_focused_ = true;
				else if (column_ == 1 && has_filter()) filter_focused_ = true;
				else more_focused_ = true;
			} else {
				list.selected = std::max(0, list.selected - 1);
			}
		}
		if (pressed & platform::BUTTON_DOWN) list.selected = std::max(0, std::min(count - 1, list.selected + 1));
		if ((pressed & platform::BUTTON_LEFT) && has_episodes) column_ = 0;
		if (pressed & platform::BUTTON_RIGHT) {
			if (column_ == 0 && count > 0) {
				const std::string id = meta_.videos[season_videos_[episodes_list_.selected]].id;
				if (id != video_id_) load_streams(id);
				column_ = 1;
			} else if (!streams_.empty()) {
				column_ = 1;
			}
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			if (column_ == 0 && count > 0) {
				const std::string id = meta_.videos[season_videos_[episodes_list_.selected]].id;
				if (id != video_id_) load_streams(id);
				column_ = 1;
			} else if (column_ == 1 && count > 0) {
				const StreamItem &st = streams_[visible_[streams_list_.selected]];
				const int64_t resume_ms = stremio().get_resume_time_ms(target_.meta_id, video_id_);
				if (resume_ms > 10000) {
					pending_stream_ = st;
					pending_resume_ms_ = resume_ms;
					playback_modal_open_ = true;
					playback_selected_ = 0;
				} else {
					play(st, false);
				}
			}
		}
	}

	more_btn_focus_ = ui::approach(more_btn_focus_, more_focused_ ? 1.0f : 0.0f, dt);
	for (int c = 0; c < 2; c++) {
		ListState &l = c == 0 ? episodes_list_ : streams_list_;
		for (size_t i = 0; i < l.focus.size(); i++) {
			const bool focused = !more_focused_ && c == column_ && (int)i == l.selected &&
					!(c == 0 && season_focused_) && !(c == 1 && filter_focused_);
			l.focus[i] = ui::approach(l.focus[i], focused ? 1.0f : 0.0f, dt);
		}
		float view = LIST_H;
		if (c == 0 && has_episodes) {
			if (has_seasons()) view -= FILTER_SPACE;
			view -= EP_PREVIEW_SPACE;
		} else if (c == 1 && has_filter()) {
			view -= FILTER_SPACE;
		}
		l.scroll = ui::follow(l.scroll, l.selected * (ROW_H + ROW_GAP), ROW_H, view, dt);
	}

	const int num_seasons = (int)seasons_.size();
	season_focus_.resize(num_seasons, 0.0f);
	for (int i = 0; i < num_seasons; i++) {
		season_focus_[i] = ui::approach(season_focus_[i], (!more_focused_ && season_focused_ && i == season_idx_) ? 1.0f : 0.0f, dt);
	}
	if (has_seasons()) {
		const std::vector<float> w = season_widths();
		float start = 0;
		for (int i = 0; i < season_idx_ && i < (int)w.size(); i++) start += w[i];
		const float view = EP_COL_W - CAPS_W - 2 * BOX_PAD;
		if (season_idx_ < (int)w.size()) {
			season_scroll_ = ui::follow(season_scroll_, start, w[season_idx_], view, dt);
		}
	}

	filter_focus_.resize(filters, 0.0f);
	for (int i = 0; i < filters; i++) {
		filter_focus_[i] = ui::approach(filter_focus_[i], (!more_focused_ && filter_focused_ && i == filter_) ? 1.0f : 0.0f, dt);
	}
	if (has_filter()) {
		const std::vector<float> w = filter_widths();
		float start = 0;
		for (int i = 0; i < filter_; i++) start += w[i];
		const float sx = has_episodes ? MARGIN + EP_COL_W + S(44) : MARGIN;
		const float view = W - MARGIN - sx - CAPS_W - 2 * BOX_PAD;
		filter_scroll_ = ui::follow(filter_scroll_, start, w[filter_], view, dt);
	}
	toast_.update(dt);
}

void DetailsScreen::draw_list(Renderer &r, ListState &list, const std::vector<ListRow> &rows, int active, float x,
		float y, float w, float h) {
	const float R = theme::RADIUS_FIELD, pad = S(22);
	for (size_t i = 0; i < rows.size(); i++) {
		const float ry = y + i * (ROW_H + ROW_GAP) - list.scroll;
		if (ry < y - S(6) || ry + ROW_H > y + h + S(6)) continue;
		const ListRow &row = rows[i];
		const float f = i < list.focus.size() ? list.focus[i] : 0.0f;
		ui::begin_focus(r, x, ry, w, ROW_H, R, f, 1.03f);
		r.rounded_rect(x, ry, w, ROW_H, R, mix(theme::BASE_300, theme::PRIMARY, 0.35f * f).with_alpha(0.84f));
		float tx = x + pad;
		if ((int)i == active) {
			ui::status(r, tx + S(6), ry + ROW_H / 2);
			tx += S(26);
		}
		float tw = w - (tx - x) - pad;
		const Color title = row.muted ? theme::BASE_CONTENT_MUTED : theme::BASE_CONTENT;
		if (!row.badge.empty()) {
			const float bw = ui::badge_width(fonts_.small, row.badge), bh = ui::badge_height(fonts_.small);
			const float by = (row.line2.empty() ? ry + ROW_H / 2 : ry + S(36) - fonts_.card_title.size() * 0.36f) - bh / 2;
			ui::badge(r, fonts_.small, row.badge, x + w - pad - bw, by, row.badge_bg, rgb(0xFFFFFF));
			tw -= bw + S(16);
		}
		if (!row.note.empty()) {
			const float nw = fonts_.body.measure(row.note);
			r.text(fonts_.body, row.note, tx + tw - nw, row.line2.empty() ? ry + ROW_H / 2 + S(8) : ry + S(36),
					theme::BASE_CONTENT_MUTED);
			tw -= nw + S(20);
		}
		if (!row.line2.empty()) {
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(row.line1, tw), tx, ry + S(36), title);
			r.text(fonts_.body, fonts_.body.ellipsize(row.line2, w - (tx - x) - pad), tx, ry + S(66), theme::BASE_CONTENT_MUTED);
		} else {
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(row.line1, tw), tx, ry + ROW_H / 2 + S(9), title);
		}
		ui::end_focus(r, x, ry, w, ROW_H, R, f);
	}
}

void DetailsScreen::draw_seasons(Renderer &r, float x, float y, float w) {
	const std::vector<float> widths = season_widths();
	float total = 0;
	for (float cw : widths) total += cw;
	const float box_w = std::min(total + 2 * BOX_PAD, w - CAPS_W);
	const float scroll = total + 2 * BOX_PAD > box_w ? season_scroll_ : 0;
	ui::glass_panel(r, x, y, box_w, BOX_H, BOX_H / 2, theme::BASE_200, 0.90f, theme::BASE_300);
	for (int pass = 0; pass < 2; pass++) {
		float cx = x + BOX_PAD - scroll;
		for (size_t i = 0; i < widths.size(); i++) {
			const float f = i < season_focus_.size() ? season_focus_[i] : 0.0f;
			const bool inside = cx >= x + BOX_PAD - 1 && cx + widths[i] <= x + box_w - BOX_PAD + 1;
			if (inside && (pass == 0) != (f > 0.5f)) {
				ui::chip(r, fonts_.body, season_label(seasons_[i]), cx, y + BOX_PAD, widths[i], CHIP_H,
						(int)i == season_idx_, f, theme::BASE_200);
			}
			cx += widths[i];
		}
	}
	const float hy = y + BOX_H / 2 + fonts_.small.size() * 0.36f;
	const float kx = x + box_w + S(16);
	ui::kbd(r, fonts_.small, "R1", kx + ui::kbd_width(fonts_.small, "L1") + S(8), hy);
	ui::kbd(r, fonts_.small, "L1", kx, hy);
}

void DetailsScreen::draw_episode_preview(Renderer &r, const Video &ep, float x, float y, float w, float h) {
	ui::glass_panel(r, x, y, w, h, theme::RADIUS_BOX, theme::BASE_200, 0.95f, theme::BASE_300);

	// 16:9 episode thumbnail on the left
	const float pad = S(14);
	const float img_x = x + pad, img_y = y + pad;
	const float img_h = h - 2 * pad;
	const float img_w = S(248);
	r.rounded_rect(img_x, img_y, img_w, img_h, theme::RADIUS_FIELD, theme::BASE_300);

	std::vector<std::string> ep_imgs;
	if (!ep.thumbnail.empty()) ep_imgs.push_back(ep.thumbnail);
	for (const std::string &u : target_.images) ep_imgs.push_back(u);
	const bool blur_ep = should_blur_episode(ep);
	const Texture &tex = images::first(ep_imgs, blur_ep);
	if (tex.valid()) {
		r.image_cover(tex, img_x, img_y, img_w, img_h);
		if (blur_ep) {
			r.rect(img_x, img_y, img_w, img_h, theme::BASE_100.with_alpha(0.32f));
			const float sbw = ui::badge_width(fonts_.small, "SPOILER BLUR");
			const float sbh = ui::badge_height(fonts_.small);
			ui::badge(r, fonts_.small, "SPOILER BLUR", img_x + (img_w - sbw) * 0.5f, img_y + (img_h - sbh) * 0.5f - S(6),
					theme::BASE_100.with_alpha(0.82f), theme::WARNING);
		}
		r.round_corners(img_x, img_y, img_w, img_h, theme::RADIUS_FIELD, theme::BASE_200);
	}

	const std::string ep_code = ep.season > 0
			? ("S" + std::to_string(ep.season) + " \xC2\xB7 E" + std::to_string(ep.episode))
			: ("Special \xC2\xB7 E" + std::to_string(ep.episode));
	const float bh = ui::badge_height(fonts_.small);
	ui::badge(r, fonts_.small, ep_code, img_x + S(10), img_y + img_h - bh - S(8), theme::PRIMARY, theme::PRIMARY_CONTENT);
	const bool ep_watched = stremio().is_watched(target_.meta_id, ep.id);
	if (ep_watched) {
		const float wbw = ui::badge_width(fonts_.small, "\xE2\x9C\x93 WATCHED");
		ui::badge(r, fonts_.small, "\xE2\x9C\x93 WATCHED", img_x + img_w - wbw - S(10), img_y + S(8), theme::ACCENT, theme::ACCENT_CONTENT);
	}

	// Episode metadata & synopsis on the right
	const float tx = img_x + img_w + S(18);
	const float tw = x + w - pad - tx;
	const std::string ep_title = ep.title.empty() ? ("Episode " + std::to_string(ep.episode)) : clean(ep.title);
	r.text(fonts_.card_title, fonts_.card_title.ellipsize(ep_title, tw), tx, y + S(38), theme::BASE_CONTENT);

	std::string meta_sub = !ep.released_date.empty() ? ("Aired " + ep.released_date) : ep_code;
	if (ep_watched) meta_sub += "   \xC2\xB7   \xE2\x9C\x93 Watched";
	if (ep.id == video_id_) meta_sub += "   \xC2\xB7   Active Stream Target";
	r.text(fonts_.small, fonts_.small.ellipsize(meta_sub, tw), tx, y + S(64),
			(ep.id == video_id_ || ep_watched) ? theme::ACCENT : theme::BASE_CONTENT_MUTED);

	const std::string synopsis = !ep.overview.empty()
			? clean(ep.overview)
			: "Select this episode with \xC3\x97 to browse available streams.";
	float sy = y + S(92);
	for (const std::string &line : fonts_.small.wrap(synopsis, tw, 3)) {
		r.text(fonts_.small, line, tx, sy, theme::BASE_CONTENT);
		sy += S(24);
	}
}

void DetailsScreen::draw_filter(Renderer &r, float x, float y, float w) {
	const std::vector<float> widths = filter_widths();
	float total = 0;
	for (float cw : widths) total += cw;
	const float box_w = std::min(total + 2 * BOX_PAD, w - CAPS_W);
	const float scroll = total + 2 * BOX_PAD > box_w ? filter_scroll_ : 0;
	ui::glass_panel(r, x, y, box_w, BOX_H, BOX_H / 2, theme::BASE_200, 0.90f, theme::BASE_300);
	for (int pass = 0; pass < 2; pass++) {
		float cx = x + BOX_PAD - scroll;
		for (size_t i = 0; i < widths.size(); i++) {
			const float f = i < filter_focus_.size() ? filter_focus_[i] : 0.0f;
			const bool inside = cx >= x + BOX_PAD - 1 && cx + widths[i] <= x + box_w - BOX_PAD + 1;
			if (inside && (pass == 0) != (f > 0.5f)) {
				const std::string label = i == 0 ? "All" : clean(addons_[i - 1]);
				ui::chip(r, fonts_.body, label, cx, y + BOX_PAD, widths[i], CHIP_H, (int)i == filter_, f, theme::BASE_200);
			}
			cx += widths[i];
		}
	}
	const float hy = y + BOX_H / 2 + fonts_.small.size() * 0.36f;
	const float kx = x + box_w + S(18);
	ui::kbd(r, fonts_.small, "R1", kx + ui::kbd_width(fonts_.small, "L1") + S(8), hy);
	ui::kbd(r, fonts_.small, "L1", kx, hy);
}

void DetailsScreen::draw_recommendations_modal(Renderer &r) {
	if (!rec_modal_open_) return;
	r.rect(0, 0, W, H, theme::BASE_100.with_alpha(0.88f));

	const float mw = std::min(S(1620), W - S(64));
	const float mh = std::min(S(580), H - S(64));
	const float mx = (W - mw) / 2, my = (H - mh) / 2;
	ui::glass_panel(r, mx, my, mw, mh, theme::RADIUS_BOX, theme::BASE_200, 0.97f, theme::BASE_300);

	const float pad = S(44);
	const float ix = mx + pad;
	const float iw = mw - 2 * pad;
	r.text(fonts_.page_header, "You Might Also Enjoy", ix, my + S(66), theme::BASE_CONTENT);
	r.text(fonts_.body, fonts_.body.ellipsize("Based on your watch history & viewer favorites", iw),
			ix, my + S(104), theme::BASE_CONTENT_MUTED);

	const int vis_cols = 5;
	const float gap = S(20);
	const float card_w = (iw - (vis_cols - 1) * gap) / (float)vis_cols;
	const float card_h = S(166);
	const float row_y = my + S(142);

	const int total_recs = (int)recommendations_.size();
	const int max_first = std::max(0, total_recs - vis_cols);
	int first_idx = std::clamp(rec_selected_ - 2, 0, max_first);
	if (rec_selected_ < first_idx) first_idx = rec_selected_;
	else if (rec_selected_ >= first_idx + vis_cols) first_idx = rec_selected_ - vis_cols + 1;
	first_idx = std::clamp(first_idx, 0, max_first);
	const int end_idx = std::min(total_recs, first_idx + vis_cols);

	for (int pass = 0; pass < 2; pass++) {
		for (int i = first_idx; i < end_idx; i++) {
			const Card &c = recommendations_[i];
			if ((pass == 0) == (c.focus > 0.5f)) continue;
			const int slot = i - first_idx;
			const float cx = ix + slot * (card_w + gap);
			draw_card(r, fonts_, c, cx, row_y, card_w, card_h);
		}
	}

	if (rec_selected_ >= 0 && rec_selected_ < (int)recommendations_.size()) {
		const Card &sel = recommendations_[rec_selected_];
		r.text(fonts_.section, fonts_.section.ellipsize(sel.title, iw), ix, row_y + card_h + S(58), theme::BASE_CONTENT);
		r.text(fonts_.body, fonts_.body.ellipsize(sel.subtitle, iw), ix, row_y + card_h + S(92), theme::ACCENT);
	}

	ui::hints(r, fonts_.small,
			{ { "\xE2\x97\x80 \xE2\x96\xB6", "Browse" }, { "\xC3\x97", "Open Title Details" }, { "\xE2\x97\x8B", "Close" } },
			ix, my + mh - S(28));
}

void DetailsScreen::draw_more_modal(Renderer &r) {
	r.rect(0, 0, W, H, theme::BASE_100.with_alpha(0.90f));

	const float mw = std::min(S(1620), W - S(64));
	const float mh = std::min(S(900), H - S(48));
	const float mx = (W - mw) / 2, my = (H - mh) / 2;
	ui::glass_panel(r, mx, my, mw, mh, theme::RADIUS_BOX, theme::BASE_200, 0.97f, theme::PRIMARY);

	const float pad = S(40);
	const float ix = mx + pad;
	const float iw = mw - 2 * pad;

	// --- Top Header & Dedicated 2-Tab Bar: [ See More Info ] | [ Cast & Crew ] ---
	const float hdr_y = my + S(56);
	const float tab0_w = ui::chip_width(fonts_.body, "See More Info") + S(16);
	const float tab1_w = ui::chip_width(fonts_.body, "Cast & Crew") + S(16);
	const float tabs_total_w = tab0_w + S(12) + tab1_w + S(110);
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(target_.name, std::max(S(240), iw - tabs_total_w - S(20))), ix, hdr_y, theme::BASE_CONTENT);

	const float tab_y = my + S(20);
	float tx_tab = ix + iw - tab0_w - tab1_w - S(12);
	ui::chip(r, fonts_.body, "See More Info", tx_tab, tab_y, tab0_w, S(44), more_tab_ == 0, more_tab_focus_[0], theme::BASE_200);
	ui::chip(r, fonts_.body, "Cast & Crew", tx_tab + tab0_w + S(12), tab_y, tab1_w, S(44), more_tab_ == 1, more_tab_focus_[1], theme::BASE_200);

	const float kbd_y = tab_y + S(22) + fonts_.small.size() * 0.36f;
	const float l1_w = ui::kbd_width(fonts_.small, "L1");
	const float r1_w = ui::kbd_width(fonts_.small, "R1");
	ui::kbd(r, fonts_.small, "L1", tx_tab - l1_w - r1_w - S(20), kbd_y);
	ui::kbd(r, fonts_.small, "R1", tx_tab - r1_w - S(12), kbd_y);

	r.rect(ix, my + S(76), iw, S(2), theme::BASE_300);

	if (more_tab_ == 0) {
		// =========================================================================
		// TAB 0: SEE MORE INFO (Extended Synopsis, Ratings, Box Office, Awards, Details)
		// =========================================================================
		float y = my + S(114);

		std::string meta_line = (target_.type == "series") ? "Series" : "Movies";
		if (!target_.release_info.empty()) meta_line += "  \xC2\xB7  " + target_.release_info;
		if (!meta_.runtime.empty()) meta_line += "  \xC2\xB7  " + meta_.runtime;
		if (!meta_.genres.empty()) meta_line += "  \xC2\xB7  " + join_strings(meta_.genres, 5);
		float bx = ix + r.text(fonts_.body, fonts_.body.ellipsize(meta_line, iw * 0.62f), ix, y, theme::BASE_CONTENT_MUTED) + S(20);
		const float by = y - fonts_.body.size() * 0.36f - ui::badge_height(fonts_.small) / 2;

		const std::string nr = normalized_rated();
		if (!nr.empty() && bx + S(90) < ix + iw) {
			bx += ui::badge(r, fonts_.small, nr, bx, by, theme::BASE_300, theme::BASE_CONTENT) + S(10);
		}
		if (!meta_.imdb_rating.empty() && bx + S(120) < ix + iw) {
			bx += ui::badge(r, fonts_.small, "IMDb " + meta_.imdb_rating, bx, by, rgb(0xD97706), rgb(0xFFFFFF)) + S(10);
		}
		if (!meta_.rotten_tomatoes.empty() && bx + S(160) < ix + iw) {
			bx += ui::badge(r, fonts_.small, "RT " + meta_.rotten_tomatoes, bx, by, rgb(0xDC2626), rgb(0xFFFFFF)) + S(10);
		}
		if (!meta_.metacritic.empty() && bx + S(130) < ix + iw) {
			bx += ui::badge(r, fonts_.small, "MC " + meta_.metacritic, bx, by, theme::SECONDARY, theme::SECONDARY_CONTENT) + S(10);
		}
		y += S(38);

		const float avail_info_h = (my + mh - S(52)) - y;
		const float plot_box_h = std::min(S(240), avail_info_h * 0.38f);
		r.rounded_rect(ix, y, iw, plot_box_h, theme::RADIUS_FIELD, theme::BASE_300.with_alpha(0.65f));
		r.text(fonts_.section, "Full Synopsis", ix + S(24), y + S(36), theme::ACCENT);
		const std::string plot = !description_.empty() ? description_ : "No extended synopsis available for this title.";
		float py = y + S(70);
		for (const std::string &line : fonts_.body.wrap(plot, iw - S(48), 5)) {
			if (py > y + plot_box_h - S(12)) break;
			r.text(fonts_.body, line, ix + S(24), py, theme::BASE_CONTENT);
			py += S(30);
		}
		y += plot_box_h + S(18);

		// 2x2 Structured Metadata Grid
		const float col_w = (iw - S(22)) * 0.5f;
		const float card_h = std::min(S(166), ((my + mh - S(52)) - y - S(16)) * 0.5f);
		auto draw_info_box = [&](float bx_pos, float by_pos, const std::string &hdr,
				const std::vector<std::pair<std::string, std::string>> &fields) {
			r.rounded_rect(bx_pos, by_pos, col_w, card_h, theme::RADIUS_FIELD, theme::BASE_300.with_alpha(0.55f));
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(hdr, col_w - S(44)), bx_pos + S(22), by_pos + S(34), theme::WARNING);
			float fy = by_pos + S(66);
			for (const auto &kv : fields) {
				if (fy > by_pos + card_h - S(10)) break;
				const float lw = r.text(fonts_.small, kv.first + ":  ", bx_pos + S(22), fy, theme::BASE_CONTENT_MUTED);
				r.text(fonts_.small, fonts_.small.ellipsize(kv.second, std::max(S(60), col_w - lw - S(44))), bx_pos + S(22) + lw, fy, theme::BASE_CONTENT);
				fy += S(27);
			}
		};

		draw_info_box(ix, y, "Release & Classification", {
			{ "Format", (target_.type == "series") ? "Series" : "Movies" },
			{ "Release Year", target_.release_info.empty() ? "\xE2\x80\x94" : target_.release_info },
			{ "Runtime & Rating", (meta_.runtime.empty() ? "\xE2\x80\x94" : meta_.runtime) +
					(nr.empty() ? "" : ("  \xC2\xB7  " + nr)) }
		});

		draw_info_box(ix + col_w + S(22), y, "Reception & Box Office", {
			{ "Critical Scores", (!meta_.imdb_rating.empty() ? ("IMDb " + meta_.imdb_rating + "/10") : "\xE2\x80\x94") +
					(!meta_.rotten_tomatoes.empty() ? ("  \xC2\xB7  RT " + meta_.rotten_tomatoes) : "") +
					(!meta_.metacritic.empty() ? ("  \xC2\xB7  MC " + meta_.metacritic) : "") },
			{ "Box Office", meta_.box_office.empty() ? "\xE2\x80\x94" : meta_.box_office },
			{ "Awards", meta_.awards.empty() ? "\xE2\x80\x94" : clean(meta_.awards) }
		});
		y += card_h + S(16);

		draw_info_box(ix, y, "Genres & Origin", {
			{ "Genres", meta_.genres.empty() ? "\xE2\x80\x94" : join_strings(meta_.genres, 6) },
			{ "Country", meta_.country.empty() ? "\xE2\x80\x94" : clean(meta_.country) },
			{ "IMDb ID", meta_.imdb_id.empty() ? target_.meta_id : meta_.imdb_id }
		});

		std::string dir_summary = credit_rows_.size() > 0 && !credit_rows_[0].items.empty() ? credit_rows_[0].items[0].name : "\xE2\x80\x94";
		if (credit_rows_.size() > 0 && credit_rows_[0].items.size() > 1) dir_summary += " +" + std::to_string(credit_rows_[0].items.size() - 1);
		std::string prod_summary = credit_rows_.size() > 1 && !credit_rows_[1].items.empty() ? credit_rows_[1].items[0].name : "\xE2\x80\x94";
		if (credit_rows_.size() > 1 && credit_rows_[1].items.size() > 1) prod_summary += " +" + std::to_string(credit_rows_[1].items.size() - 1);
		std::string cast_summary = credit_rows_.size() > 3 && !credit_rows_[3].items.empty()
				? (std::to_string(credit_rows_[3].items.size()) + " (" + credit_rows_[3].items[0].name + ")")
				: "\xE2\x80\x94";

		draw_info_box(ix + col_w + S(22), y, "Key Credits Overview", {
			{ "Director", dir_summary },
			{ "Producers", prod_summary },
			{ "Cast", cast_summary }
		});

		ui::hints(r, fonts_.small,
				{ { "L1 / R1", "Cast & Crew" },
				  { "\xC3\x97", "Cast & Crew" },
				  { "\xE2\x97\x8B", "Close" } },
				ix, my + mh - S(22));
		return;
	}

	// =========================================================================
	// TAB 1: CAST & CREW (4 Neatly Organized Rows with Portrait Headshots)
	// Strictly contained 4-card horizontal window per row + scale-safe height
	// =========================================================================
	float y = my + S(102);
	r.text(fonts_.small, fonts_.small.ellipsize("Click any actor or director to browse their filmography", iw),
			ix, y, theme::BASE_CONTENT_MUTED);
	y += S(12);

	const float rows_bottom = my + mh - S(48);
	const float avail_rows_h = std::max(S(480), rows_bottom - y);
	const float row_step = avail_rows_h / 4.0f;
	const float hdr_h = std::min(S(34), row_step * 0.22f);
	const float card_h = std::min(S(124), row_step - hdr_h - S(8));

	const int visible_cols = 4;
	const float card_gap = S(16);
	const float card_w = (iw - (visible_cols - 1) * card_gap) / (float)visible_cols;
	const float pic_h = std::max(S(64), card_h - S(18));
	const float pic_w = std::min(S(80), pic_h * 0.78f);

	for (int r_idx = 0; r_idx < (int)credit_rows_.size(); r_idx++) {
		const CreditRow &row = credit_rows_[r_idx];
		const float ry = y + r_idx * row_step;
		const bool row_active = (!more_tab_focused_ && r_idx == credit_row_idx_);

		// Row Header Title + Count / Scroll Window Badge
		const Color hdr_col = row_active ? theme::ACCENT : theme::WARNING;
		const float hw = r.text(fonts_.card_title, row.title, ix, ry + S(24), hdr_col);

		const int total_items = (int)row.items.size();
		const int max_first = std::max(0, total_items - visible_cols);
		int first_col = std::clamp((int)std::round(row.scroll), 0, max_first);
		if (row_active && total_items > 0) {
			const int sel = std::clamp(credit_col_idx_, 0, total_items - 1);
			if (sel < first_col) first_col = sel;
			else if (sel >= first_col + visible_cols) first_col = sel - visible_cols + 1;
			first_col = std::clamp(first_col, 0, max_first);
		}
		const int end_col = std::min(total_items, first_col + visible_cols);

		std::string badge_lbl = std::to_string(total_items);
		if (total_items > visible_cols) {
			badge_lbl = (first_col > 0 ? "\xE2\x97\x80 " : "") +
					std::to_string(first_col + 1) + "\xE2\x80\x93" + std::to_string(end_col) +
					" / " + std::to_string(total_items) +
					(end_col < total_items ? " \xE2\x96\xB6" : "");
		}
		ui::badge(r, fonts_.small, badge_lbl, ix + hw + S(12), ry + S(3),
				row_active && total_items > visible_cols ? theme::PRIMARY : theme::BASE_300,
				row_active && total_items > visible_cols ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);

		const float cy = ry + hdr_h;
		if (row.items.empty()) {
			r.rounded_rect(ix, cy, std::min(iw, S(460)), card_h, theme::RADIUS_FIELD, theme::BASE_300.with_alpha(0.35f));
			r.text(fonts_.body, "\xE2\x80\x94", ix + S(22), cy + card_h * 0.5f + S(8), theme::BASE_CONTENT_MUTED);
			continue;
		}

		// Render strictly the visible_cols cards inside [ix, ix + iw] so nothing ever overflows off-screen
		for (int pass = 0; pass < 2; pass++) {
			for (int c_idx = first_col; c_idx < end_col; c_idx++) {
				const PersonChip &p = row.items[c_idx];
				if ((pass == 0) == (p.focus > 0.5f)) continue;
				const int slot = c_idx - first_col;
				const float cx = ix + slot * (card_w + card_gap);

				const float R = theme::RADIUS_FIELD;
				const Color card_bg = mix(theme::BASE_300, theme::PRIMARY, 0.38f * p.focus);
				ui::begin_focus(r, cx, cy, card_w, card_h, R, p.focus, 1.03f, theme::PRIMARY);
				r.rounded_rect(cx, cy, card_w, card_h, R, card_bg);

				// Small Headshot Picture strictly contained on the left of the card
				const float px = cx + S(10), py = cy + (card_h - pic_h) * 0.5f;
				const float pic_r = S(12);
				r.rounded_rect(px, py, pic_w, pic_h, pic_r, theme::BASE_100);

				const Texture &headshot = p.photo.empty() ? Texture() : images::get(p.photo);
				if (headshot.valid()) {
					r.image_cover(headshot, px, py, pic_w, pic_h);
					r.round_corners(px, py, pic_w, pic_h, pic_r, card_bg);
				} else {
					const float av_sz = std::min(S(54), pic_w - S(10));
					ui::avatar(r, fonts_.section, p.name, px + (pic_w - av_sz) * 0.5f, py + (pic_h - av_sz) * 0.5f, av_sz);
				}

				// Name & Role / Character strictly ellipsized inside card_w
				const float tx = px + pic_w + S(12);
				const float tw = std::max(S(60), card_w - (tx - cx) - S(12));

				const auto name_lines = fonts_.body.wrap(p.name, tw, 2);
				float ny = cy + (name_lines.size() > 1 ? S(30) : S(40));
				for (const std::string &nl : name_lines) {
					r.text(fonts_.body, fonts_.body.ellipsize(nl, tw), tx, ny, theme::BASE_CONTENT);
					ny += S(22);
				}

				const std::string role_str = p.role.empty() ? row.title : p.role;
				r.text(fonts_.small, fonts_.small.ellipsize(role_str, tw), tx, ny + S(4),
						p.focus > 0.3f ? theme::ACCENT : theme::BASE_CONTENT_MUTED);

				if (p.focus > 0.25f && ny + S(26) <= cy + card_h - S(6)) {
					r.text(fonts_.small, fonts_.small.ellipsize("\xC3\x97 Search", tw), tx, cy + card_h - S(10), theme::WARNING);
				}

				ui::end_focus(r, cx, cy, card_w, card_h, R, p.focus);
			}
		}
	}

	ui::hints(r, fonts_.small,
			{ { "\xE2\x96\xB2 \xE2\x96\xBC", "Select" },
			  { "\xE2\x97\x80 \xE2\x96\xB6", "Browse" },
			  { "L1 / R1", "See More Info" },
			  { "\xC3\x97", "Search" },
			  { "\xE2\x97\x8B", "Close" } },
			ix, my + mh - S(20));
}

void DetailsScreen::draw_android_tv_streams_screen(Renderer &r) {
	// Screen 2 for TV Shows: Dedicated Episode Torrents / Streams Screen
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(target_.name, W - 2 * MARGIN), MARGIN, S(94), theme::BASE_CONTENT);

	const Video *ep = meta_.find_video(video_id_);
	std::string sub_hdr = "Select a Stream / Torrent";
	if (ep) {
		sub_hdr = clean(MetaItem::video_label(*ep));
		if (!ep->released_date.empty()) sub_hdr += "   \xC2\xB7   Aired " + ep->released_date;
	}
	r.text(fonts_.section, sub_hdr, MARGIN, S(140), theme::ACCENT);

	const float top_y = S(182);
	const float left_w = S(580);
	const float panel_h = H - S(94) - top_y;

	// Left Panel: Episode Card & Synopsis
	ui::glass_panel(r, MARGIN, top_y, left_w, panel_h, theme::RADIUS_BOX, theme::BASE_200, 0.95f, theme::BASE_300);
	if (ep) {
		const float pad = S(22);
		const float img_x = MARGIN + pad, img_y = top_y + pad;
		const float img_w = left_w - 2 * pad, img_h = S(296);
		r.rounded_rect(img_x, img_y, img_w, img_h, theme::RADIUS_FIELD, theme::BASE_300);

		std::vector<std::string> ep_imgs;
		if (!ep->thumbnail.empty()) ep_imgs.push_back(ep->thumbnail);
		for (const std::string &u : target_.images) ep_imgs.push_back(u);
		const bool blur_ep = should_blur_episode(*ep);
		const Texture &tex = images::first(ep_imgs, blur_ep);
		if (tex.valid()) {
			r.image_cover(tex, img_x, img_y, img_w, img_h);
			if (blur_ep) {
				r.rect(img_x, img_y, img_w, img_h, theme::BASE_100.with_alpha(0.32f));
				const float sbw = ui::badge_width(fonts_.small, "SPOILER BLUR");
				const float sbh = ui::badge_height(fonts_.small);
				ui::badge(r, fonts_.small, "SPOILER BLUR", img_x + (img_w - sbw) * 0.5f, img_y + (img_h - sbh) * 0.5f,
						theme::BASE_100.with_alpha(0.82f), theme::WARNING);
			}
			r.round_corners(img_x, img_y, img_w, img_h, theme::RADIUS_FIELD, theme::BASE_200);
		}

		const std::string ep_code = ep->season > 0
				? ("Season " + std::to_string(ep->season) + " \xC2\xB7 Episode " + std::to_string(ep->episode))
				: ("Special \xC2\xB7 Episode " + std::to_string(ep->episode));
		const float ep_badge_w = img_w - S(28);
		const std::string fit_ep_code = fonts_.small.ellipsize(ep_code, ep_badge_w);
		ui::badge(r, fonts_.small, fit_ep_code, img_x + S(14), img_y + img_h - ui::badge_height(fonts_.small) - S(12),
				theme::PRIMARY, theme::PRIMARY_CONTENT);

		float ty = img_y + img_h + S(38);
		const std::string ep_title = ep->title.empty() ? ("Episode " + std::to_string(ep->episode)) : clean(ep->title);
		for (const std::string &line : fonts_.section.wrap(ep_title, img_w, 2)) {
			r.text(fonts_.section, line, img_x, ty, theme::BASE_CONTENT);
			ty += S(34);
		}
		ty += S(8);

		const std::string synopsis = !ep->overview.empty() ? clean(ep->overview) : "Choose any stream on the right to start playback.";
		for (const std::string &line : fonts_.body.wrap(synopsis, img_w, 8)) {
			if (ty > top_y + panel_h - S(72)) break;
			r.text(fonts_.body, line, img_x, ty, theme::BASE_CONTENT_MUTED);
			ty += S(28);
		}

		ui::badge(r, fonts_.small, "Press \xE2\x97\x80 / \xE2\x96\xB6 to switch Prev / Next Episode",
				img_x, top_y + panel_h - S(52), theme::BASE_300, theme::BASE_CONTENT);
	}

	// Right Panel: Add-on Filter + Torrents / Streams List
	const float sx = MARGIN + left_w + S(40);
	const float sw = W - MARGIN - sx;
	float list_y = top_y;
	float list_h = panel_h;

	if (has_filter()) {
		draw_filter(r, sx, list_y, sw);
		list_y += FILTER_SPACE;
		list_h -= FILTER_SPACE;
	}

	if (!streams_status_.empty()) {
		r.text(fonts_.body, streams_status_, sx, list_y + S(48), theme::BASE_CONTENT_MUTED);
	}

	std::vector<ListRow> rows;
	for (int i : visible_) {
		const StreamItem &s = streams_[i];
		const bool playable = !s.playable_url().empty();
		std::string name = s.name;
		if (name.rfind(s.addon_name, 0) == 0) name.erase(0, s.addon_name.size());
		ListRow row{ clean(s.addon_name + "\n" + name), clean(playable ? s.details() : s.unsupported_reason()), !playable };
		if (playable) {
			seeders_badge(s.seeders, row.badge, row.badge_bg);
			row.note = clean(s.size_label);
		}
		rows.push_back(row);
	}
	draw_list(r, streams_list_, rows, -1, sx, list_y, sw, list_h);

	ui::hints(r, fonts_.small,
			{ { "\xC3\x97", "Play Stream" },
			  { "L1 / R1", "Filter Add-on" },
			  { "\xE2\x97\x80 \xE2\x96\xB6", "Prev / Next Episode" },
			  { "\xE2\x96\xB3", "Play Trailer" },
			  { "\xE2\x97\x8B", "Back to Episode Selector" } },
			MARGIN, H - S(36));
}

void DetailsScreen::draw_kids_restricted_panel(Renderer &r, float x, float y, float w, float h) {
	ui::glass_panel(r, x, y, w, h, theme::RADIUS_BOX, theme::BASE_200, 0.94f, theme::WARNING);
	const bool scanning = (kids_verdict_ == content_filter::Verdict::UNVERIFIED && stremio().is_kids_scan_active());
	const std::string badge_lbl = scanning ? "VERIFYING AGE RATING" : "KIDS MODE RESTRICTED";
	ui::badge(r, fonts_.small, badge_lbl, x + S(32), y + S(28),
			scanning ? theme::PRIMARY : theme::WARNING,
			scanning ? theme::PRIMARY_CONTENT : theme::WARNING_CONTENT);

	const std::string nr = normalized_rated();
	const std::string heading = scanning
			? "Checking this title's age rating for Kids Mode\xE2\x80\xA6"
			: (kids_verdict_ == content_filter::Verdict::BLOCKED
					? ("This title" + (nr.empty() ? "" : (" (" + nr + ")")) + " is restricted in Kids Mode")
					: "Unverified age rating \xE2\x80\x94 blocked in Kids Mode");
	r.text(fonts_.section, fonts_.section.ellipsize(heading, w - S(64)), x + S(32), y + S(96), theme::BASE_CONTENT);

	const std::string body = "Playback and streams are unavailable for this title.";
	float by = y + S(136);
	for (const std::string &line : fonts_.body.wrap(body, w - S(64), 3)) {
		r.text(fonts_.body, line, x + S(32), by, theme::BASE_CONTENT_MUTED);
		by += S(30);
	}
}

void DetailsScreen::draw_android_tv(Renderer &r) {
	if (atv_streams_page_ && !kids_blocked()) {
		draw_android_tv_streams_screen(r);
		return;
	}

	// --- Hero Header ---
	float y = S(88);
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(target_.name, W - 2 * MARGIN), MARGIN, y, theme::BASE_CONTENT);
	y += S(38);

	std::string info = target_.type.empty() ? "" : std::string(1, (char)toupper(target_.type[0])) + target_.type.substr(1);
	if (!target_.release_info.empty()) info += "  \xC2\xB7  " + target_.release_info;
	if (!meta_.runtime.empty()) info += "  \xC2\xB7  " + meta_.runtime;
	if (!meta_.genres.empty()) info += "  \xC2\xB7  " + join_strings(meta_.genres, 3);
	const float info_w = r.text(fonts_.body, info, MARGIN, y, theme::BASE_CONTENT_MUTED);

	float bx = MARGIN + info_w + (info.empty() ? 0 : S(18));
	const float by = y - fonts_.body.size() * 0.36f - ui::badge_height(fonts_.small) / 2;
	const std::string nr = normalized_rated();
	if (!nr.empty()) {
		bx += ui::badge(r, fonts_.small, nr, bx, by, theme::BASE_300, theme::BASE_CONTENT) + S(10);
	}
	if (!meta_.imdb_rating.empty()) {
		bx += ui::badge(r, fonts_.small, "IMDb " + meta_.imdb_rating, bx, by, rgb(0xD97706), rgb(0xFFFFFF)) + S(10);
	}
	if (!meta_.rotten_tomatoes.empty()) {
		bx += ui::badge(r, fonts_.small, "RT " + meta_.rotten_tomatoes, bx, by, rgb(0xDC2626), rgb(0xFFFFFF)) + S(10);
	}
	if (!meta_.metacritic.empty()) {
		bx += ui::badge(r, fonts_.small, "MC " + meta_.metacritic, bx, by, theme::SECONDARY, theme::SECONDARY_CONTENT) + S(10);
	}
	if (stremio().in_library(target_.meta_id)) {
		bx += ui::badge(r, fonts_.small, "In library", bx, by, theme::ACCENT, theme::ACCENT_CONTENT) + S(10);
	}
	if (profiles::kids_mode()) {
		ui::draw_kids_badge(r, fonts_.small, profiles::kids_max_age(), bx, by);
	}

	y += S(30);
	if (!meta_error_.empty() && !has_meta_) {
		r.text(fonts_.body, "Couldn't load details: " + meta_error_, MARGIN, y, theme::ERROR);
		y += S(24);
	}
	const auto desc_lines = fonts_.body.wrap(description_, S(1420), 2);
	for (const std::string &line : desc_lines) {
		r.text(fonts_.body, line, MARGIN, y, theme::BASE_CONTENT);
		y += S(24);
	}

	// Credits line
	std::string credits;
	if (!meta_.directors.empty()) credits += "Director: " + clean(join_strings(meta_.directors, 2));
	if (!meta_.cast.empty()) {
		if (!credits.empty()) credits += "   \xC2\xB7   ";
		credits += "Cast: " + clean(join_strings(meta_.cast, 4));
	}
	if (!credits.empty()) {
		y += S(4);
		r.text(fonts_.small, fonts_.small.ellipsize(credits, W - 2 * MARGIN), MARGIN, y, theme::BASE_CONTENT_MUTED);
		y += S(20);
	}

	// --- Side-scroll action menu bar ---
	const float act_y = std::max(y + S(6), S(248)), act_h = S(46), act_gap = S(12);
	float ax = MARGIN;
	for (int i = 0; i < (int)actions_.size(); i++) {
		const ActionBtn &btn = actions_[i];
		const float aw = std::max(S(118), ui::chip_width(fonts_.small, btn.label) + S(8));
		const bool active = (i == 0) || (btn.id == "library" && stremio().in_library(target_.meta_id));
		ui::chip(r, fonts_.small, btn.label, ax, act_y, aw, act_h, active, btn.focus);
		ax += aw + act_gap;
	}

	if (kids_blocked()) {
		const float panel_y = std::max(act_y + act_h + S(24), S(320));
		const float panel_h = S(260);
		draw_kids_restricted_panel(r, MARGIN, panel_y, W - 2 * MARGIN, panel_h);

		const float rec_hdr_y = panel_y + panel_h + S(44);
		const float rec_hdr_w = r.text(fonts_.section, "You Might Also Enjoy", MARGIN, rec_hdr_y, theme::BASE_CONTENT);
		const float rec_sub_x = MARGIN + rec_hdr_w + S(24);
		if (rec_sub_x < W - MARGIN - S(80)) {
			r.text(fonts_.small, fonts_.small.ellipsize("Kids-approved recommendations", W - MARGIN - rec_sub_x),
					rec_sub_x, rec_hdr_y - S(2), theme::BASE_CONTENT_MUTED);
		}
		const float rec_y = rec_hdr_y + S(18);
		const float rec_w = S(280), rec_h = S(144), rec_gap = S(18);
		if (recommendations_.empty()) {
			r.text(fonts_.body, "No Kids-approved recommendations loaded yet.", MARGIN, rec_y + S(46), theme::BASE_CONTENT_MUTED);
		} else {
			r.begin_clip(MARGIN - S(40), 0, W - 2 * MARGIN + S(80), H);
			for (int pass = 0; pass < 2; pass++) {
				for (int i = 0; i < (int)recommendations_.size(); i++) {
					const Card &c = recommendations_[i];
					if ((pass == 0) == (c.focus > 0.5f)) continue;
					const float cx = MARGIN + i * (rec_w + rec_gap) - rec_scroll_;
					if (cx + rec_w < MARGIN - S(40) || cx > W - MARGIN + S(40)) continue;
					draw_card(r, fonts_, c, cx, rec_y, rec_w, rec_h);
				}
			}
			r.end_clip();
		}
		ui::hints(r, fonts_.small,
				{ { "\xC3\x97", "Select" },
				  { "\xE2\x97\x8B", "Back" } },
				MARGIN, H - S(36));
		return;
	}

	const bool has_episodes = is_episodic_title(target_.type, has_meta_, meta_);

	if (has_episodes) {
		// --- TV Shows Screen 1: Season Bar + Side-Scrolling Episode Selector + "You Might Also Enjoy" ---
		float sec_y = std::max(act_y + act_h + S(16), S(314));
		if (has_seasons()) {
			draw_seasons(r, MARGIN, sec_y, W - 2 * MARGIN);
			sec_y += S(68);
		} else {
			r.text(fonts_.section, "Episodes", MARGIN, sec_y + S(26), theme::BASE_CONTENT);
			sec_y += S(38);
		}

		// Side-scrolling horizontal episode selector cards
		const float card_w = S(390), card_h = S(248), card_gap = S(18);
		const float img_h = S(146);
		const float R = theme::RADIUS_BOX;

		if (season_videos_.empty()) {
			r.text(fonts_.body, streams_status_.empty() ? "Loading episodes\xE2\x80\xA6" : streams_status_,
					MARGIN, sec_y + S(60), theme::BASE_CONTENT_MUTED);
		} else {
			r.begin_clip(MARGIN - S(40), 0, W - 2 * MARGIN + S(80), H);
			for (int pass = 0; pass < 2; pass++) {
				for (int i = 0; i < (int)season_videos_.size(); i++) {
					const float f = i < (int)episodes_list_.focus.size() ? episodes_list_.focus[i] : 0.0f;
					if ((pass == 0) == (f > 0.5f)) continue;
					const float cx = MARGIN + i * (card_w + card_gap) - ep_horiz_scroll_;
					if (cx + card_w < MARGIN - S(40) || cx > W - MARGIN + S(40)) continue;

					const Video &ep = meta_.videos[season_videos_[i]];
					const bool is_active = (ep.id == video_id_);

					ui::begin_focus(r, cx, sec_y, card_w, card_h, R, f, 1.04f, theme::PRIMARY);
					r.rounded_rect(cx, sec_y, card_w, card_h, R, mix(theme::BASE_300, theme::PRIMARY, 0.22f * f).with_alpha(0.90f));

					// 16:9 Thumbnail at top of card
					r.rounded_rect(cx + S(8), sec_y + S(8), card_w - S(16), img_h, theme::RADIUS_FIELD, theme::BASE_300);
					std::vector<std::string> ep_imgs;
					if (!ep.thumbnail.empty()) ep_imgs.push_back(ep.thumbnail);
					for (const std::string &u : target_.images) ep_imgs.push_back(u);
					const bool blur_ep = should_blur_episode(ep);
					const Texture &tex = images::first(ep_imgs, blur_ep);
					if (tex.valid()) {
						r.image_cover(tex, cx + S(8), sec_y + S(8), card_w - S(16), img_h);
						if (blur_ep) {
							r.rect(cx + S(8), sec_y + S(8), card_w - S(16), img_h, theme::BASE_100.with_alpha(0.32f));
							const float sbw = ui::badge_width(fonts_.small, "SPOILER BLUR");
							const float sbh = ui::badge_height(fonts_.small);
							ui::badge(r, fonts_.small, "SPOILER BLUR",
									cx + (card_w - sbw) * 0.5f, sec_y + S(8) + (img_h - sbh) * 0.5f - S(4),
									theme::BASE_100.with_alpha(0.82f), theme::WARNING);
						}
						r.round_corners(cx + S(8), sec_y + S(8), card_w - S(16), img_h, theme::RADIUS_FIELD,
								mix(theme::BASE_200, theme::PRIMARY, 0.22f * f));
					}

					const std::string ep_code = ep.season > 0
							? ("S" + std::to_string(ep.season) + " \xC2\xB7 E" + std::to_string(ep.episode))
							: ("Special \xC2\xB7 E" + std::to_string(ep.episode));
					const float bh = ui::badge_height(fonts_.small);
					ui::badge(r, fonts_.small, ep_code, cx + S(18), sec_y + S(8) + img_h - bh - S(8),
							is_active ? theme::ACCENT : theme::PRIMARY,
							is_active ? theme::ACCENT_CONTENT : theme::PRIMARY_CONTENT);

					const bool ep_watched = stremio().is_watched(target_.meta_id, ep.id);
					const int64_t ep_resume_ms = stremio().get_resume_time_ms(target_.meta_id, ep.id);
					if (ep_watched) {
						ui::badge(r, fonts_.small, "\xE2\x9C\x93 WATCHED", cx + S(18), sec_y + S(16),
								theme::ACCENT, theme::ACCENT_CONTENT);
					} else if (ep_resume_ms > 10000) {
						const int rem_min = (int)(ep_resume_ms / 60000);
						const std::string res_lbl = rem_min > 0 ? ("\xE2\x96\xB6 RESUME " + std::to_string(rem_min) + "m") : "\xE2\x96\xB6 RESUME";
						ui::badge(r, fonts_.small, res_lbl, cx + S(18), sec_y + S(16),
								theme::WARNING, theme::WARNING_CONTENT);
						if (const LibraryItem *li = stremio().library_item(target_.meta_id)) {
							if (li->video_id == ep.id && li->duration > 0) {
								const float ratio = std::clamp((float)((double)ep_resume_ms / (double)li->duration), 0.05f, 0.95f);
								const float bar_w = card_w - S(28);
								r.rounded_rect(cx + S(14), sec_y + S(8) + img_h - S(5), bar_w, S(4), S(2), theme::BASE_100.with_alpha(0.75f));
								r.rounded_rect(cx + S(14), sec_y + S(8) + img_h - S(5), bar_w * ratio, S(4), S(2), theme::WARNING);
							}
						}
					}

					if (!ep.released_date.empty()) {
						const float dbw = ui::badge_width(fonts_.small, ep.released_date);
						ui::badge(r, fonts_.small, ep.released_date, cx + card_w - S(18) - dbw, sec_y + S(16),
								theme::BASE_100.with_alpha(0.78f), theme::BASE_CONTENT);
					}

					// Title & Synopsis below thumbnail
					const float tx = cx + S(16), tw = card_w - S(32);
					const std::string ep_title = ep.title.empty() ? ("Episode " + std::to_string(ep.episode)) : clean(ep.title);
					r.text(fonts_.card_title, fonts_.card_title.ellipsize(ep_title, tw), tx, sec_y + img_h + S(36), theme::BASE_CONTENT);

					const std::string syn = !ep.overview.empty() ? clean(ep.overview) : "Press \xC3\x97 to view torrents & streams for this episode.";
					float sy = sec_y + img_h + S(62);
					for (const std::string &line : fonts_.small.wrap(syn, tw, 2)) {
						r.text(fonts_.small, line, tx, sy, theme::BASE_CONTENT_MUTED);
						sy += S(22);
					}

					ui::end_focus(r, cx, sec_y, card_w, card_h, R, f);
				}
			}
			r.end_clip();
		}

		// --- "You Might Also Enjoy" Row at Bottom ---
		const float rec_hdr_y = sec_y + card_h + S(40);
		const float rec_hdr_w = r.text(fonts_.section, "You Might Also Enjoy", MARGIN, rec_hdr_y, theme::BASE_CONTENT);
		const float rec_sub_x = MARGIN + rec_hdr_w + S(24);
		if (rec_sub_x < W - MARGIN - S(80)) {
			r.text(fonts_.small, fonts_.small.ellipsize("Based on your watch history & viewer favorites", W - MARGIN - rec_sub_x),
					rec_sub_x, rec_hdr_y - S(2), theme::BASE_CONTENT_MUTED);
		}

		const float rec_y = rec_hdr_y + S(18);
		const float rec_w = S(280), rec_h = S(144), rec_gap = S(18);
		if (recommendations_.empty()) {
			r.text(fonts_.body, "Loading similar movies & TV shows\xE2\x80\xA6", MARGIN, rec_y + S(48), theme::BASE_CONTENT_MUTED);
		} else {
			r.begin_clip(MARGIN - S(40), 0, W - 2 * MARGIN + S(80), H);
			for (int pass = 0; pass < 2; pass++) {
				for (int i = 0; i < (int)recommendations_.size(); i++) {
					const Card &c = recommendations_[i];
					if ((pass == 0) == (c.focus > 0.5f)) continue;
					const float cx = MARGIN + i * (rec_w + rec_gap) - rec_scroll_;
					if (cx + rec_w < MARGIN - S(40) || cx > W - MARGIN + S(40)) continue;
					draw_card(r, fonts_, c, cx, rec_y, rec_w, rec_h);
				}
			}
			r.end_clip();
		}
	} else {
		// --- Movies: streams above side-scrolling recommendations ---
		const float streams_w = W - 2 * MARGIN;
		const float hdr_y = std::max(act_y + act_h + S(22), S(324));
		const float st_hdr_w = r.text(fonts_.section, "Streams & Torrents", MARGIN, hdr_y, theme::BASE_CONTENT);

		if (has_filter()) {
			const float fx = MARGIN + std::max(S(300), st_hdr_w + S(24));
			const float fw = W - MARGIN - fx;
			draw_filter(r, fx, hdr_y - S(26), fw);
		}

		const float list_y = hdr_y + S(20);
		const float list_h = std::max(S(240), S(742) - list_y);
		if (!streams_status_.empty()) {
			r.text(fonts_.body, streams_status_, MARGIN, list_y + S(44), theme::BASE_CONTENT_MUTED);
		}
		std::vector<ListRow> rows;
		for (int i : visible_) {
			const StreamItem &s = streams_[i];
			const bool playable = !s.playable_url().empty();
			std::string name = s.name;
			if (name.rfind(s.addon_name, 0) == 0) name.erase(0, s.addon_name.size());
			ListRow row{ clean(s.addon_name + "\n" + name), clean(playable ? s.details() : s.unsupported_reason()), !playable };
			if (playable) {
				seeders_badge(s.seeders, row.badge, row.badge_bg);
				row.note = clean(s.size_label);
			}
			rows.push_back(row);
		}
		draw_list(r, streams_list_, rows, -1, MARGIN, list_y, streams_w, list_h);

		// --- Side-Scrolling "You Might Also Enjoy" Row at Bottom of Movie Page ---
		const float rec_hdr_y = std::max(list_y + list_h + S(36), S(780));
		const float rec_hdr_w = r.text(fonts_.section, "You Might Also Enjoy", MARGIN, rec_hdr_y, theme::BASE_CONTENT);
		const float rec_sub_x = MARGIN + rec_hdr_w + S(24);
		if (rec_sub_x < W - MARGIN - S(80)) {
			r.text(fonts_.small, fonts_.small.ellipsize("Based on your watch history & viewer favorites", W - MARGIN - rec_sub_x),
					rec_sub_x, rec_hdr_y - S(2), theme::BASE_CONTENT_MUTED);
		}

		const float rec_y = rec_hdr_y + S(18);
		const float rec_w = S(280), rec_h = S(140), rec_gap = S(18);
		if (recommendations_.empty()) {
			r.text(fonts_.body, "Loading similar movies & TV shows\xE2\x80\xA6", MARGIN, rec_y + S(46), theme::BASE_CONTENT_MUTED);
		} else {
			r.begin_clip(MARGIN - S(40), 0, W - 2 * MARGIN + S(80), H);
			for (int pass = 0; pass < 2; pass++) {
				for (int i = 0; i < (int)recommendations_.size(); i++) {
					const Card &c = recommendations_[i];
					if ((pass == 0) == (c.focus > 0.5f)) continue;
					const float cx = MARGIN + i * (rec_w + rec_gap) - rec_scroll_;
					if (cx + rec_w < MARGIN - S(40) || cx > W - MARGIN + S(40)) continue;
					draw_card(r, fonts_, c, cx, rec_y, rec_w, rec_h);
				}
			}
			r.end_clip();
		}
	}

	const bool saved = stremio().in_library(target_.meta_id);
	const char *accept_lbl = (atv_zone_ == ATV_EPISODES) ? "Select Episode -> View Torrents"
			: (atv_zone_ == ATV_RECOMMENDATIONS) ? "Open Title"
			: (atv_zone_ == ATV_MOVIE_STREAMS) ? "Play Stream" : "Select";
	const char *sq_lbl = (atv_zone_ == ATV_EPISODES && !season_videos_.empty()) ? "Mark Watched / Unwatched"
			: (saved ? "Remove Library" : "+ Library");
	ui::hints(r, fonts_.small,
			{ { "\xC3\x97", accept_lbl },
			  { "\xE2\x96\xB3", "Play Trailer" },
			  { "\xE2\x96\xA1", sq_lbl },
			  { "OPTIONS", "Switch Layout" },
			  { "\xE2\x97\x8B", "Back" } },
			MARGIN, H - S(36));
}

void DetailsScreen::draw_classic(Renderer &r) {
	float y = S(98);
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(target_.name, W - 2 * MARGIN), MARGIN, y, theme::BASE_CONTENT);
	y += S(42);
	std::string info = target_.type.empty() ? "" : std::string(1, (char)toupper(target_.type[0])) + target_.type.substr(1);
	if (!target_.release_info.empty()) info += "  \xC2\xB7  " + target_.release_info;
	if (!meta_.runtime.empty()) info += "  \xC2\xB7  " + meta_.runtime;
	if (!meta_.genres.empty()) info += "  \xC2\xB7  " + join_strings(meta_.genres, 3);
	const float info_w = r.text(fonts_.body, info, MARGIN, y, theme::BASE_CONTENT_MUTED);

	float bx = MARGIN + info_w + (info.empty() ? 0 : S(18));
	const float by = y - fonts_.body.size() * 0.36f - ui::badge_height(fonts_.small) / 2;
	const std::string nr = normalized_rated();
	if (!nr.empty()) {
		bx += ui::badge(r, fonts_.small, nr, bx, by, theme::BASE_300, theme::BASE_CONTENT) + S(10);
	}
	if (!meta_.imdb_rating.empty()) {
		bx += ui::badge(r, fonts_.small, "IMDb " + meta_.imdb_rating, bx, by, rgb(0xD97706), rgb(0xFFFFFF)) + S(10);
	}
	if (!meta_.rotten_tomatoes.empty()) {
		bx += ui::badge(r, fonts_.small, "RT " + meta_.rotten_tomatoes, bx, by, rgb(0xDC2626), rgb(0xFFFFFF)) + S(10);
	}
	if (!meta_.metacritic.empty()) {
		bx += ui::badge(r, fonts_.small, "MC " + meta_.metacritic, bx, by, theme::SECONDARY, theme::SECONDARY_CONTENT) + S(10);
	}
	if (stremio().in_library(target_.meta_id)) {
		bx += ui::badge(r, fonts_.small, "In library", bx, by, theme::ACCENT, theme::ACCENT_CONTENT) + S(10);
	}
	if (profiles::kids_mode()) {
		ui::draw_kids_badge(r, fonts_.small, profiles::kids_max_age(), bx, by);
	}

	y += S(30);
	if (!meta_error_.empty() && !has_meta_) {
		r.text(fonts_.body, "Couldn't load details: " + meta_error_, MARGIN, y, theme::ERROR);
		y += S(24);
	}
	for (const std::string &line : fonts_.body.wrap(description_, S(1240), 2)) {
		r.text(fonts_.body, line, MARGIN, y, theme::BASE_CONTENT);
		y += S(24);
	}

	std::string credits;
	if (!meta_.directors.empty()) {
		credits += "Director: " + clean(join_strings(meta_.directors, 2));
	}
	if (!meta_.cast.empty()) {
		if (!credits.empty()) credits += "   \xC2\xB7   ";
		credits += "Cast: " + clean(join_strings(meta_.cast, 3));
	}
	if (!credits.empty()) {
		y += S(4);
		r.text(fonts_.small, fonts_.small.ellipsize(credits, W - 2 * MARGIN), MARGIN, y, theme::BASE_CONTENT_MUTED);
		y += S(20);
	}

	// Top action row in Classic mode: See More Info + Cast & Crew + You Might Also Enjoy + Play Trailer badge
	const float btn_y = std::max(y + S(6), S(258));
	const std::string lbl0 = "See More Info";
	const std::string lbl1 = "Cast & Crew";
	const std::string lbl2 = recommendations_.empty() ? "You Might Also Enjoy" : ("You Might Also Enjoy (" + std::to_string(recommendations_.size()) + ")");
	const std::string top_lbls[3] = { lbl0, lbl1, lbl2 };

	float cx = MARGIN;
	for (int i = 0; i < 3; i++) {
		const float cw = ui::chip_width(fonts_.small, top_lbls[i]);
		const bool focused = more_focused_ && classic_top_idx_ == i;
		ui::chip(r, fonts_.small, top_lbls[i], cx, btn_y, cw, S(42), focused, focused ? more_btn_focus_ : 0.0f);
		cx += cw + S(12);
	}

	if (!kids_blocked() && meta_.has_trailer()) {
		const std::string tr_lbl = "\xE2\x96\xB6 Play Trailer [\xE2\x96\xB3]";
		ui::badge(r, fonts_.small, tr_lbl, cx, btn_y + S(5), theme::ACCENT.with_alpha(0.24f), theme::ACCENT);
	}

	if (kids_blocked()) {
		draw_kids_restricted_panel(r, MARGIN, LIST_Y, W - 2 * MARGIN, S(300));
		ui::hints(r, fonts_.small,
				{ { "\xC3\x97", "Back" },
				  { "OPTIONS", "Switch Layout" },
				  { "\xE2\x97\x8B", "Back" } },
				MARGIN, H - S(40));
		return;
	}

	const bool has_episodes = is_episodic_title(target_.type, has_meta_, meta_);
	float streams_x = MARGIN;
	if (has_episodes) {
		const float ew = EP_COL_W;
		const float ep_hdr_w = r.text(fonts_.section, "Episodes", MARGIN, LISTS_TOP, theme::BASE_CONTENT);
		if (!seasons_.empty()) {
			const std::string s_info = season_label(seasons_[season_idx_]) + "  \xC2\xB7  " +
					std::to_string(season_videos_.size()) + (season_videos_.size() == 1 ? " episode" : " episodes");
			r.text(fonts_.small, s_info, MARGIN + ep_hdr_w + S(16), LISTS_TOP - S(2), theme::BASE_CONTENT_MUTED);
		}

		float ep_y = LIST_Y, ep_h = LIST_H;
		if (has_seasons()) {
			draw_seasons(r, MARGIN, ep_y, ew);
			ep_y += FILTER_SPACE;
			ep_h -= FILTER_SPACE;
		}
		if (!season_videos_.empty()) {
			const int sel = std::clamp(episodes_list_.selected, 0, (int)season_videos_.size() - 1);
			draw_episode_preview(r, meta_.videos[season_videos_[sel]], MARGIN, ep_y, ew, EP_PREVIEW_H);
			ep_y += EP_PREVIEW_SPACE;
			ep_h -= EP_PREVIEW_SPACE;
		}

		std::vector<ListRow> rows;
		int active = -1;
		for (size_t i = 0; i < season_videos_.size(); i++) {
			const Video &v = meta_.videos[season_videos_[i]];
			const std::string line1 = (v.episode > 0 ? ("E" + std::to_string(v.episode) + "  \xC2\xB7  ") : "") +
					(v.title.empty() ? ("Episode " + std::to_string(v.episode)) : clean(v.title));
			const std::string line2 = !v.overview.empty() ? clean(v.overview) : "";
			ListRow row{ line1, line2, false };
			row.note = v.released_date;
			if (stremio().is_watched(target_.meta_id, v.id)) {
				row.badge = "\xE2\x9C\x93 Watched";
				row.badge_bg = theme::ACCENT;
			} else if (stremio().get_resume_time_ms(target_.meta_id, v.id) > 10000) {
				row.badge = "\xE2\x96\xB6 Resume";
				row.badge_bg = theme::PRIMARY;
			}
			rows.push_back(row);
			if (v.id == video_id_) active = (int)i;
		}
		draw_list(r, episodes_list_, rows, active, MARGIN, ep_y, ew, ep_h);
		streams_x = MARGIN + ew + S(44);
	}

	std::string title = "Streams";
	if (has_meta_ && is_episodic_title(target_.type, has_meta_, meta_)) {
		if (const Video *v = meta_.find_video(video_id_)) title += "  \xC2\xB7  " + clean(MetaItem::video_label(*v));
	}
	const float sw = W - MARGIN - streams_x;
	r.text(fonts_.section, fonts_.section.ellipsize(title, sw), streams_x, LISTS_TOP, theme::BASE_CONTENT);
	if (!streams_status_.empty()) {
		r.text(fonts_.body, streams_status_, streams_x, LISTS_TOP + S(60), theme::BASE_CONTENT_MUTED);
	}
	float list_y = LIST_Y, list_h = LIST_H;
	if (has_filter()) {
		draw_filter(r, streams_x, LIST_Y, sw);
		list_y += FILTER_SPACE;
		list_h -= FILTER_SPACE;
	}
	std::vector<ListRow> rows;
	for (int i : visible_) {
		const StreamItem &s = streams_[i];
		const bool playable = !s.playable_url().empty();
		std::string name = s.name;
		if (name.rfind(s.addon_name, 0) == 0) name.erase(0, s.addon_name.size());
		ListRow row{ clean(s.addon_name + "\n" + name), clean(playable ? s.details() : s.unsupported_reason()), !playable };
		if (playable) {
			seeders_badge(s.seeders, row.badge, row.badge_bg);
			row.note = clean(s.size_label);
		}
		rows.push_back(row);
	}
	draw_list(r, streams_list_, rows, -1, streams_x, list_y, sw, list_h);

	const bool saved = stremio().in_library(target_.meta_id);
	const char *accept_label = more_focused_ ? "Select Option"
			: season_focused_ ? "Next Season"
			: filter_focused_ ? "Show Streams"
			: column_ == 0 ? "Load Episode Streams" : "Play";
	const std::string tri_hint = meta_.has_trailer() ? "Play Trailer" : (saved ? "In Library" : "+ Library");
	ui::hints(r, fonts_.small,
			{ { "\xC3\x97", accept_label },
			  { "\xE2\x96\xB3", tri_hint },
			  { "\xE2\x96\xA1", saved ? "Remove from Library" : "Add to Library" },
			  { "OPTIONS", "Switch Layout" },
			  { "\xE2\x97\x8B", "Back" } },
			MARGIN, H - S(40));
}

void DetailsScreen::draw(Renderer &r) {
	// Backdrop, darkened (solid overlay: alpha on solids is proven on PS4).
	const Texture &art = images::first(target_.images);
	if (art.valid()) {
		r.image_cover(art, 0, 0, W, H);
		r.rect(0, 0, W, H, theme::BASE_100.with_alpha(0.78f));
	}

	if (theme::details_layout_android_tv()) {
		draw_android_tv(r);
	} else {
		draw_classic(r);
	}

	if (more_open_) {
		draw_more_modal(r);
	}
	if (rec_modal_open_) {
		draw_recommendations_modal(r);
	}
	if (playback_modal_open_) {
		draw_playback_modal(r);
	}
	toast_.draw(r, fonts_.body, W / 2, H - S(120));
}
