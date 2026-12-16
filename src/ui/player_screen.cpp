#include "player_screen.h"

#include "../core/charset.h"
#include "../core/introdb.h"
#include "../core/languages.h"
#include "../core/stremio.h"
#include "../net/http.h"
#include "../net/images.h"
#include "../net/urls.h"
#include "../platform/platform.h"
#include "../youtube/youtube_related.h"
#include "screensaver.h"
#include "tab_bar.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <new>

namespace {

using theme::S;

const float W = 1920, H = 1080;
const double SEEK_STEP = 10.0;
const double SEEK_APPLY_DELAY = 0.6; // wait for more presses before seeking
const double OVERLAY_HIDE = 4.0;
const double REPORT_EVERY = 1.0;

// Panel layout (right side).
const theme::ScaledFloat PANEL_W{ 900 };
float panel_x() { return W - PANEL_W; }
float col_sub_x() { return panel_x() + S(48); }
const theme::ScaledFloat COL_SUB_W{ 470 };
float col_audio_x() { return col_sub_x() + COL_SUB_W + S(36); }
float col_audio_w() { return W - S(48) - col_audio_x(); }
const theme::ScaledFloat LIST_TOP{ 170 }, ROW_H{ 70 }, ROW_GAP{ 8 };
float list_bottom() { return H - S(188); }
const tabs::DynamicMetric PANEL_X{ panel_x };
const tabs::DynamicMetric COL_SUB_X{ col_sub_x };
const tabs::DynamicMetric COL_AUDIO_X{ col_audio_x };
const tabs::DynamicMetric COL_AUDIO_W{ col_audio_w };
const tabs::DynamicMetric LIST_BOTTOM{ list_bottom };

const char *PREF_SUB = "subtitle_language.txt";
const char *PREF_AUDIO = "audio_language.txt";
const float SPEED_VALUES[] = { 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
const char *SPEED_LABELS[] = { "0.5x", "0.75x", "1.0x", "1.25x", "1.5x", "2.0x" };
constexpr int SPEED_COUNT = 6;

std::string format_time(double seconds) {
	const int s = (int)std::max(0.0, seconds);
	char buf[32];
	if (s >= 3600) {
		snprintf(buf, sizeof(buf), "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
	} else {
		snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
	}
	return buf;
}

std::string read_pref(const char *name) {
	std::string v;
	if (!platform::read_file(platform::data_dir() + name, v)) return "";
	while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ')) v.pop_back();
	return v;
}

void write_pref(const char *name, const std::string &value) {
	platform::write_file(platform::data_dir() + name, value + "\n");
}

// Two codes for the same language ("en" / "eng" / "English")?
bool same_language(const std::string &a, const std::string &b) {
	if (a.empty() || b.empty()) return false;
	return language_name(a) == language_name(b);
}

} // namespace

PlayerScreen::PlayerScreen(Fonts &fonts, Navigator &nav, const Args &args)
	: fonts_(fonts), nav_(nav), args_(args), player_(VideoPlayer::create()) {
	const int64_t resume_ms = (args_.external || args_.restart || args_.is_trailer)
			? 0 : stremio().player_start(args_.meta_id, args_.video_id, args_.has_meta ? &args_.meta : nullptr);
	intro_resumed_ = resume_ms > 15000;
	intro_resume_position_ = resume_ms / 1000.0;
	session_ = !args_.external;
	images::trim_vram(24);
	platform::log("player: open %s at %.1f s", urls::for_log(args_.stream.playable_url()).c_str(), resume_ms / 1000.0);
	if (args_.external && !args_.external_audio_url.empty()) {
		player_->open_separate(args_.stream.playable_url(), args_.external_audio_url,
				args_.stream.request_headers, resume_ms / 1000.0);
	} else {
		player_->open(args_.stream.playable_url(), args_.stream.request_headers, resume_ms / 1000.0);
	}
	overlay_timer_ = OVERLAY_HIDE;
	pref_sub_lang_ = read_pref(PREF_SUB);
	pref_audio_lang_ = read_pref(PREF_AUDIO);
	const std::string vol_cfg = read_pref("volume.cfg");
	if (!vol_cfg.empty()) {
		try {
			volume_ = std::clamp(std::stof(vol_cfg), 0.0f, 1.0f);
			if (volume_ > 0.01f) prev_volume_ = volume_;
		} catch (...) {}
	}
	if (player_) {
		player_->set_volume(volume_);
		player_->set_speed(current_speed());
	}
	autoplay_enabled_ = !args_.external && VideoPlayer::autoplay_selected();
	check_next_episode();
	if (!args_.external) fetch_intro_timestamps();
	if (args_.external && args_.stream.addon_name == "YouTube") fetch_related();
	fetch_sponsor_segments(resume_ms <= 250);
	rebuild_subtitle_options();

	// Subtitles from add-ons (OpenSubtitles etc.), matched to this file when
	// the stream says which file it is.
	if (!args_.is_trailer && !args_.external) {
		std::weak_ptr<int> alive = alive_;
		const std::string expected_vid = args_.video_id;
		const std::string type = args_.type.empty() ? "movie" : args_.type;
		stremio().request_subtitles(type, args_.video_id, &args_.stream, [this, alive, expected_vid](std::vector<SubtitleItem> &subs) {
			if (alive.expired() || args_.video_id != expected_vid) return;
			for (SubtitleItem &s : subs) addon_subs_.push_back(s);
			rebuild_subtitle_options();
			auto_select();
			fetch_intro_cues_if_needed();
		});
	}
}

PlayerScreen::~PlayerScreen() {
	if (session_) {
		stremio().player_stop();
	}
}

bool PlayerScreen::prevents_idle_screensaver() const {
	if (still_watching_open_ || !player_) return false;
	const VideoPlayer::State st = player_->state();
	return st == VideoPlayer::PLAYING || st == VideoPlayer::OPENING || st == VideoPlayer::BUFFERING;
}

void PlayerScreen::show_overlay() {
	overlay_timer_ = OVERLAY_HIDE;
}

void PlayerScreen::fetch_related() {
	const uint64_t generation = ++related_generation_;
	related_videos_.clear();
	related_panel_.selected = 0;
	related_status_ = "Loading related videos...";
	const std::weak_ptr<int> alive = alive_;
	youtube::related_async(args_.video_id, [this, alive, generation](youtube::SearchResult result) {
		if (alive.expired() || generation != related_generation_) return;
		related_videos_ = std::move(result.videos);
		related_status_ = std::move(result.error);
	});
}

void PlayerScreen::fetch_sponsor_segments(bool starts_at_zero) {
	const uint64_t generation = ++sponsor_generation_;
	sponsor_segments_.clear();
	sponsor_last_position_ = -1.0;
	sponsor_zero_start_eligible_ = starts_at_zero;
	if (!sponsorblock::may_lookup(sponsorblock::enabled(), args_.external,
			args_.stream.addon_name, args_.video_id)) return;

	http::Request request;
	if (!sponsorblock::make_request(args_.video_id, request)) return;
	const std::weak_ptr<int> alive = alive_;
	const std::string expected_id = args_.video_id;
	const uint64_t consent_revision = sponsorblock::consent_revision();
	http::send(request,
			[this, alive, generation, expected_id, consent_revision](http::Response &response) {
				if (alive.expired() || generation != sponsor_generation_ ||
						args_.video_id != expected_id || !sponsorblock::enabled() ||
						sponsorblock::consent_revision() != consent_revision) return;
				if (response.status == 404 && response.error.empty()) return;
				if (!response.ok()) {
					toast_.show("SponsorBlock lookup unavailable", true);
					return;
				}
				const std::shared_ptr<sponsorblock::ParsedResponse> parsed =
						std::static_pointer_cast<sponsorblock::ParsedResponse>(response.payload);
				if (!parsed || !parsed->valid) {
					toast_.show("SponsorBlock response invalid", true);
					return;
				}
				const double current_position = player_ ? player_->position() : -1.0;
				if (pending_seek_ >= 0.0 || current_position < 0.0 ||
						(sponsor_last_position_ >= 0.0 &&
						(current_position < sponsor_last_position_ ||
						current_position - sponsor_last_position_ > 8.0))) {
					sponsor_zero_start_eligible_ = false;
				}
				sponsor_segments_ = std::move(parsed->segments);
				sponsor_last_position_ = current_position;
			},
			[](http::Response &response) {
				if (!response.ok()) {
					std::string().swap(response.body);
					return;
				}
				response.payload = sponsorblock::parse_response_payload(response.body);
				std::string().swap(response.body);
			});
}

void PlayerScreen::update_sponsor_skip(double position, double dt) {
	if (!sponsorblock::enabled()) {
		sponsor_zero_start_eligible_ = false;
		sponsor_last_position_ = position;
		return;
	}
	if (!player_ || menu_open_ || related_panel_.focused) {
		if (sponsor_last_position_ >= 0.0 &&
				std::fabs(position - sponsor_last_position_) > 0.25) sponsor_zero_start_eligible_ = false;
		sponsor_last_position_ = position;
		return;
	}
	if (pending_seek_ >= 0.0) {
		sponsor_zero_start_eligible_ = false;
		sponsor_last_position_ = position;
		return;
	}
	if (player_->state() != VideoPlayer::PLAYING) {
		if (sponsor_last_position_ >= 0.0 &&
				std::fabs(position - sponsor_last_position_) > 0.25) sponsor_zero_start_eligible_ = false;
		sponsor_last_position_ = position;
		return;
	}
	const double max_frame_advance = std::clamp(dt * 4.0 + 1.0, 3.0, 8.0);
	if (sponsor_last_position_ < 0.0) {
		sponsor_last_position_ = position;
		return;
	}
	if (sponsor_segments_.empty()) {
		const double advance = position - sponsor_last_position_;
		if (advance < 0.0 || advance > max_frame_advance) sponsor_zero_start_eligible_ = false;
		sponsor_last_position_ = position;
		return;
	}
	const int candidate = sponsorblock::crossed_segment(
			sponsor_segments_, sponsor_last_position_, position, max_frame_advance,
			sponsor_zero_start_eligible_);
	if (candidate < 0) {
		if (position < sponsor_last_position_ ||
				position - sponsor_last_position_ > max_frame_advance) {
			sponsor_zero_start_eligible_ = false;
		}
		sponsor_last_position_ = position;
		return;
	}

	sponsorblock::Segment &segment = sponsor_segments_[static_cast<size_t>(candidate)];
	double target = segment.end;
	const double duration = player_->duration();
	if (duration > 0.0) target = std::min(target, std::max(0.0, duration - 0.25));
	if (target <= position + 0.5) {
		sponsor_last_position_ = position;
		return;
	}
	segment.skipped = true;
	sponsor_zero_start_eligible_ = false;
	sponsor_last_position_ = target;
	player_->seek(target);
	if (session_) stremio().player_seeked((int64_t)(target * 1000.0), (int64_t)(duration * 1000.0));
	toast_.show("Skipped sponsor segment");
}

void PlayerScreen::play_related() {
	if (related_resolving_ || related_panel_.selected < 0 ||
			related_panel_.selected >= static_cast<int>(related_videos_.size())) return;
	play_youtube_video(related_videos_[static_cast<size_t>(related_panel_.selected)], -1);
}

void PlayerScreen::play_youtube_video(const youtube::Video &selected, int playlist_index) {
	if (related_resolving_) return;
	const youtube::Video video = selected;
	const uint64_t generation = ++related_resolve_generation_;
	const std::weak_ptr<int> alive = alive_;
	related_resolving_ = true;
	toast_.show("Loading selected video...");
	youtube::resolve_async(video.id, [this, alive, generation, video, playlist_index](youtube::ResolvedStream stream) {
		if (alive.expired() || generation != related_resolve_generation_) return;
		related_resolving_ = false;
		if (!stream.error.empty() || stream.url.empty()) {
			toast_.show(stream.error.empty() ? "No supported stream is available" : stream.error, true);
			return;
		}
		args_.video_id = video.id;
		args_.title = stream.title.empty() ? video.title : stream.title;
		args_.subtitle = video.channel;
		args_.stream.url = stream.url;
		args_.stream.description = args_.title;
		args_.stream.request_headers = {
				"User-Agent: " + stream.user_agent, "Referer: https://www.youtube.com/"};
		args_.external_audio_url = stream.audio_url;
		if (playlist_index < 0) args_.youtube_playlist.clear();
		args_.youtube_playlist_index = playlist_index;
		player_.reset();
		player_ = VideoPlayer::create();
		images::trim_vram(24);
		player_->set_volume(volume_);
		player_->set_speed(current_speed());
		if (stream.audio_url.empty()) {
			player_->open(stream.url, args_.stream.request_headers, 0);
		} else {
			player_->open_separate(stream.url, stream.audio_url, args_.stream.request_headers, 0);
		}
		fetch_sponsor_segments(true);
		pending_seek_ = -1;
		saved_resume_pos_ = -1;
		last_state_ = VideoPlayer::IDLE;
		audio_tracks_.clear();
		sub_options_.clear();
		sub_kind_ = SubtitleOption::OFF;
		sub_id_ = -1;
		audio_auto_done_ = false;
		user_chose_audio_ = false;
		user_chose_subtitles_ = false;
		rebuild_subtitle_options();
		related_panel_.focused = false;
		show_overlay();
		fetch_related();
	});
}

void PlayerScreen::set_volume_level(float vol) {
	volume_ = std::clamp(vol, 0.0f, 1.0f);
	if (volume_ > 0.01f) prev_volume_ = volume_;
	if (player_) player_->set_volume(volume_);
	write_pref("volume.cfg", std::to_string(volume_));
}

void PlayerScreen::step_volume(float delta) {
	set_volume_level(volume_ + delta);
	char buf[32];
	if (volume_ <= 0.001f) {
		snprintf(buf, sizeof(buf), "Volume: Muted");
	} else {
		snprintf(buf, sizeof(buf), "Volume: %d%%", (int)(volume_ * 100.0f + 0.5f));
	}
	toast_.show(buf);
	show_overlay();
}

void PlayerScreen::draw_volume_slider(Renderer &r, float x, float y, float w, float h, bool focused) {
	const float R = theme::RADIUS_FIELD;
	const float f = focused ? 1.0f : 0.0f;
	ui::begin_focus(r, x, y, w, h, R, f, 1.02f);
	r.rounded_rect(x, y, w, h, R, mix(theme::BASE_200, theme::PRIMARY, 0.28f * f));
	if (focused) {
		r.rounded_rect(x - S(2), y - S(2), w + S(4), h + S(4), R + S(2), theme::PRIMARY.with_alpha(0.6f));
	}

	const char *icon = volume_ <= 0.001f ? "MUTE" : "VOL";
	r.text(fonts_.small, icon, x + S(12), y + h / 2 + S(5),
			volume_ <= 0.001f ? theme::WARNING : (focused ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT));

	const float bar_x = x + S(62);
	const float bar_w = w - S(126);
	const float bar_h = S(6);
	const float bar_y = y + (h - bar_h) / 2;
	ui::progress(r, bar_x, bar_y, bar_w, bar_h, volume_);

	char pct_buf[16];
	snprintf(pct_buf, sizeof(pct_buf), "%d%%", (int)(volume_ * 100.0f + 0.5f));
	r.text(fonts_.small, pct_buf, x + w - S(52), y + h / 2 + S(5), focused ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT_MUTED);

	ui::end_focus(r, x, y, w, h, R, f);
}

float PlayerScreen::current_speed() const {
	return SPEED_VALUES[std::clamp(speed_idx_, 0, SPEED_COUNT - 1)];
}

void PlayerScreen::step_speed(int delta) {
	speed_idx_ = std::clamp(speed_idx_ + delta, 0, SPEED_COUNT - 1);
	if (player_) player_->set_speed(current_speed());
	char buf[48];
	snprintf(buf, sizeof(buf), "Playback Speed: %s", SPEED_LABELS[speed_idx_]);
	toast_.show(buf);
	show_overlay();
}

bool PlayerScreen::is_series_episode() const {
	if (args_.is_trailer || args_.external) return false;
	if (args_.type == "movie" || args_.type == "tv" || args_.type == "channel") return false;
	if (args_.has_meta && (args_.meta.type == "movie" || args_.meta.type == "tv" || args_.meta.type == "channel")) {
		return false;
	}
	if (args_.type == "series" || (args_.has_meta && args_.meta.type == "series")) return true;
	char id_buf[64] = {};
	int s = 0, e = 0;
	if (!args_.video_id.empty() && sscanf(args_.video_id.c_str(), "%63[^:]:%d:%d", id_buf, &s, &e) == 3 && s > 0 && e > 0) {
		return true;
	}
	if (args_.has_meta && args_.meta.videos.size() > 1) {
		for (const Video &v : args_.meta.videos) {
			if (v.season > 0 && v.episode > 0) return true;
		}
	}
	return false;
}

namespace {

bool is_watermark_cue(const std::string &text) {
	std::string lower = text;
	for (char &c : lower) c = (char)tolower((unsigned char)c);
	return lower.find("opensubtitles") != std::string::npos ||
			lower.find("subtitles by") != std::string::npos ||
			lower.find("synced and corrected") != std::string::npos ||
			lower.find("sync and corrections") != std::string::npos ||
			lower.find("www.") != std::string::npos ||
			lower.find("http://") != std::string::npos ||
			lower.find("https://") != std::string::npos ||
			lower.find("subscene") != std::string::npos ||
			lower.find("addic7ed") != std::string::npos;
}

bool is_music_or_theme_cue(const std::string &text) {
	if (text.find("\xE2\x99\xAA") != std::string::npos || text.find("\xE2\x99\xAB") != std::string::npos) return true;
	std::string lower = text;
	for (char &c : lower) c = (char)tolower((unsigned char)c);
	return lower.find("[theme") != std::string::npos ||
			lower.find("(theme") != std::string::npos ||
			lower.find("[intro") != std::string::npos ||
			lower.find("[opening") != std::string::npos ||
			lower.find("(opening") != std::string::npos ||
			lower.find("[music") != std::string::npos ||
			lower.find("(music") != std::string::npos ||
			lower.find("theme song") != std::string::npos ||
			lower.find("theme music") != std::string::npos ||
			lower.find("opening theme") != std::string::npos ||
			lower.find("opening credits") != std::string::npos ||
			lower.find("main title") != std::string::npos;
}

bool is_recap_phrase(const std::string &text) {
	std::string lower = text;
	for (char &c : lower) c = (char)tolower((unsigned char)c);
	return lower.find("previously on") != std::string::npos ||
			lower.find("last time on") != std::string::npos ||
			lower.find("on the last episode") != std::string::npos ||
			lower.find("in the previous") != std::string::npos ||
			lower.find("earlier on") != std::string::npos ||
			lower.find("story so far") != std::string::npos ||
			lower.find("[recap") != std::string::npos ||
			lower.find("(recap") != std::string::npos ||
			lower.find("recap:") != std::string::npos;
}

} // namespace

void PlayerScreen::sync_active_intro_window(double pos) {
	if (!is_series_episode() || intro_windows_.empty()) {
		active_window_idx_ = -1;
		intro_available_ = false;
		intro_verified_ = false;
		intro_skipped_ = false;
		return;
	}

	// 1. First check if playback is currently inside (or within 2s of entering) any unskipped window
	for (int i = 0; i < (int)intro_windows_.size(); i++) {
		const IntroWindow &w = intro_windows_[i];
		if (w.skipped) continue;
		if (pos >= w.start - 2.0 && pos < w.end - 0.4) {
			active_window_idx_ = i;
			intro_start_ = w.start;
			intro_end_ = w.end;
			intro_verified_ = w.verified;
			intro_is_recap_ = w.is_recap;
			intro_skipped_ = w.skipped;
			intro_available_ = true;
			return;
		}
	}

	// 2. Otherwise lock onto the earliest upcoming unskipped verified window (e.g. Recap at 0s, then Intro at 120s)
	int best_idx = -1;
	for (int i = 0; i < (int)intro_windows_.size(); i++) {
		const IntroWindow &w = intro_windows_[i];
		if (w.skipped || w.end <= pos + 1.5) continue;
		if (best_idx < 0) {
			best_idx = i;
		} else {
			const IntroWindow &cur = intro_windows_[best_idx];
			if (w.verified != cur.verified) {
				if (w.verified) best_idx = i;
			} else if (w.start < cur.start - 5.0) {
				best_idx = i;
			} else if (std::fabs(w.start - cur.start) <= 5.0 && w.score > cur.score) {
				best_idx = i;
			}
		}
	}
	if (best_idx >= 0) {
		const IntroWindow &best = intro_windows_[best_idx];
		active_window_idx_ = best_idx;
		intro_start_ = best.start;
		intro_end_ = best.end;
		intro_verified_ = best.verified;
		intro_is_recap_ = best.is_recap;
		intro_skipped_ = best.skipped;
		intro_available_ = true;
	} else {
		active_window_idx_ = -1;
		intro_available_ = false;
		intro_verified_ = false;
		intro_skipped_ = false;
	}
}

void PlayerScreen::merge_intro_windows(const std::vector<IntroWindow> &incoming, bool from_api) {
	if (!is_series_episode() || incoming.empty()) return;
	if (from_api) intro_from_api_ = true;

	std::vector<IntroWindow> merged;
	for (const IntroWindow &w : intro_windows_) {
		if (w.verified && w.score >= 200.0) {
			merged.push_back(w);
		}
	}
	for (const IntroWindow &nw : incoming) {
		bool dup = false;
		for (IntroWindow &ew : merged) {
			if (ew.is_recap == nw.is_recap &&
					std::fabs(ew.start - nw.start) <= 5.0 &&
					std::fabs(ew.end - nw.end) <= 5.0) {
				if (nw.score > ew.score) {
					const bool was_skipped = ew.skipped;
					ew = nw;
					ew.skipped = was_skipped;
				}
				dup = true;
				break;
			}
		}
		if (!dup) merged.push_back(nw);
	}
	std::sort(merged.begin(), merged.end(), [](const IntroWindow &a, const IntroWindow &b) {
		if (std::fabs(a.start - b.start) > 4.0) return a.start < b.start;
		return a.score > b.score;
	});
	intro_windows_.swap(merged);

	double best_intro_score = -1.0;
	bool has_recap = false;
	bool has_intro = false;
	for (const IntroWindow &w : intro_windows_) {
		if (w.is_recap) {
			has_recap = true;
		} else {
			has_intro = true;
			const double dur = w.end - w.start;
			if (dur >= 8.0 && dur <= 140.0 && w.score > best_intro_score) {
				best_intro_score = w.score;
				intro_duration_ = dur;
				intro_duration_known_ = true;
			}
		}
	}

	const double cur_pos = pending_seek_ >= 0 ? pending_seek_ : (player_ ? player_->position() : 0.0);
	sync_active_intro_window(cur_pos);

	if (!has_recap || !has_intro) {
		if (!addon_cues_.empty()) analyze_cues_for_intro(addon_cues_);
		else if (!intro_cues_.empty()) analyze_cues_for_intro(intro_cues_);
	}
}

void PlayerScreen::analyze_cues_for_intro(const std::vector<SubtitleCue> &cues) {
	if (!is_series_episode() || cues.empty()) return;

	// Preserve any API-verified or container chapter-verified windows already in intro_windows_
	std::vector<IntroWindow> kept;
	bool has_api_recap = false;
	bool has_api_intro = false;
	for (const IntroWindow &w : intro_windows_) {
		if (w.verified && w.score >= 200.0) {
			kept.push_back(w);
			if (w.is_recap) has_api_recap = true;
			else has_api_intro = true;
		}
	}
	if (has_api_recap && has_api_intro) return;
	intro_windows_ = kept;

	// 1. Check for explicit SDH music / theme song cue blocks in the first 7.5 minutes
	double m_start = -1.0, m_end = -1.0;
	for (const SubtitleCue &c : cues) {
		if (c.start > 450.0) break;
		if (is_watermark_cue(c.text)) continue;
		if (is_music_or_theme_cue(c.text)) {
			if (m_start < 0.0) {
				m_start = c.start;
				m_end = c.end;
			} else if (c.start <= m_end + 14.0) {
				m_end = std::max(m_end, c.end);
			} else if (m_end - m_start >= 10.0 && m_end - m_start <= 115.0) {
				break;
			} else {
				m_start = c.start;
				m_end = c.end;
			}
		}
	}
	if (!has_api_intro && m_start >= 0.0 && (m_end - m_start) >= 10.0 && (m_end - m_start) <= 115.0) {
		double exact_end = m_end + 0.3;
		for (const SubtitleCue &c : cues) {
			if (c.start >= m_end - 1.0 && !is_watermark_cue(c.text) && !is_music_or_theme_cue(c.text)) {
				if (c.start <= m_end + 16.0) exact_end = c.start - 0.25;
				break;
			}
		}
		const double s0 = std::max(0.0, m_start - 0.3);
		const double e0 = std::max(s0 + 8.0, exact_end);
		intro_windows_.push_back({ s0, e0, 110.0, true, false, false });
	}

	// 2. Spoken dialogue analysis for BOTH Recap ("Previously on...") AND Opening Theme Intro
	std::vector<SubtitleCue> spoken;
	spoken.reserve(120);
	bool has_recap_marker = false;
	double recap_marker_time = -1.0;
	int recap_marker_idx = -1;
	for (const SubtitleCue &c : cues) {
		if (c.start > 480.0) break;
		if (is_watermark_cue(c.text)) continue;
		if (c.start <= 45.0 && is_recap_phrase(c.text)) {
			has_recap_marker = true;
			if (recap_marker_time < 0.0) recap_marker_time = c.start;
		}
		if (is_music_or_theme_cue(c.text)) continue;
		if (has_recap_marker && recap_marker_idx < 0 && c.start <= 45.0 && is_recap_phrase(c.text)) {
			recap_marker_idx = (int)spoken.size();
		}
		spoken.push_back(c);
	}

	if (spoken.size() >= 3) {
		// Candidate A (Intro): Episode begins directly with opening theme before first spoken dialogue at 10s..110s
		if (!has_api_intro && !has_recap_marker && spoken[0].start >= 10.0 && spoken[0].start <= 110.0) {
			const double dur = spoken[0].start;
			double score = 0.0;
			if (intro_duration_known_) {
				const double diff = std::fabs(dur - intro_duration_);
				score = 35.0 - std::min(22.0, diff * 0.75);
				if (diff <= 6.0) score += 30.0;
				else if (dur >= 18.0 && dur <= 95.0) score += 14.0;
			} else {
				if (dur >= 18.0 && dur <= 98.0) score = 46.0;
				else if (dur >= 10.0 && dur < 18.0) score = 28.0;
				else score = 22.0;
			}
			intro_windows_.push_back({ 0.0, std::max(8.0, spoken[0].start - 0.25), score, true, false, false });
		}

		// Candidate B (Intro): Spoken dialogue (Recap or Cold Open) followed by a 12s..110s non-dialogue theme gap
		int best_intro_gap_idx = -1;
		double best_intro_score = -1.0;
		for (size_t i = 0; i + 1 < spoken.size(); i++) {
			const double g_start = spoken[i].end;
			const double g_end = spoken[i + 1].start;
			if (g_start < 2.5 || g_start > 420.0) continue;
			const double dur = g_end - g_start;
			if (dur < 12.0 || dur > 110.0) continue;

			double score = 0.0;
			if (intro_duration_known_) {
				const double diff = std::fabs(dur - intro_duration_);
				score = 30.0 - std::min(22.0, diff * 0.85);
				if (diff <= 5.5) score += 40.0;
				else if (dur >= 20.0 && dur <= 98.0) score += 20.0;
			} else {
				// Without an API show duration reference, do not penalize 60s-98s HBO/Netflix/Anime intros
				if (dur >= 20.0 && dur <= 98.0) score = 42.0;
				else if (dur >= 14.0 && dur < 20.0) score = 26.0;
				else score = 20.0;
			}
			if (is_recap_phrase(spoken[i].text) || has_recap_marker) {
				score += 24.0;
			}
			if (i >= 2) score += 10.0;

			if (score > best_intro_score) {
				best_intro_score = score;
				best_intro_gap_idx = (int)i;
			}
		}

		double detected_intro_start = -1.0;
		double detected_intro_end = -1.0;
		if (!has_api_intro && best_intro_gap_idx >= 0 && best_intro_score >= 18.0) {
			detected_intro_start = spoken[best_intro_gap_idx].end + 0.15;
			detected_intro_end = spoken[best_intro_gap_idx + 1].start - 0.25;
			if (detected_intro_end > detected_intro_start + 9.0) {
				intro_windows_.push_back({ detected_intro_start, detected_intro_end, best_intro_score + 60.0, true, false, false });
			}
		}

		// Candidate C (Recap): Detect the full Recap block [0.0 .. recap_end]
		if (!has_api_recap) {
			double recap_end = -1.0;

			if (has_recap_marker) {
				double best_pause_score = -1.0;
				double best_pause_target = -1.0;
				const double search_min = std::max(14.0, recap_marker_time + 10.0);
				const double search_max = (detected_intro_start > 25.0 && detected_intro_start < 150.0)
						? (detected_intro_start - 4.0)
						: 145.0;
				for (size_t i = 0; i + 1 < spoken.size(); i++) {
					if (recap_marker_idx >= 0 && (int)i < recap_marker_idx + 2) continue;
					const double p_start = spoken[i].end;
					const double p_end = spoken[i + 1].start;
					if (p_start < search_min || p_start > search_max) continue;
					if (is_recap_phrase(spoken[i].text)) continue;
					const double gap = p_end - p_start;
					if (gap < 1.8) continue;

					double p_score = gap * 10.0;
					if (p_start >= 22.0 && p_start <= 105.0) p_score += 25.0;
					for (const SubtitleCue &mc : cues) {
						if (mc.start >= p_start - 0.5 && mc.end <= p_end + 0.5 && is_music_or_theme_cue(mc.text)) {
							p_score += 30.0;
							break;
						}
					}
					if (p_score > best_pause_score) {
						best_pause_score = p_score;
						best_pause_target = p_end - 0.25;
					}
				}
				if (best_pause_target >= 15.0) {
					recap_end = best_pause_target;
				} else if (detected_intro_start >= 16.0 && detected_intro_start <= 135.0) {
					recap_end = detected_intro_start;
				}
			} else if (spoken[0].start <= 6.5 && detected_intro_start >= 22.0 && detected_intro_start <= 115.0) {
				for (size_t i = 0; i + 1 < spoken.size(); i++) {
					const double p_start = spoken[i].end;
					const double p_end = spoken[i + 1].start;
					if (p_start < 18.0 || p_start > detected_intro_start - 8.0) continue;
					const double gap = p_end - p_start;
					if (gap >= 3.2 && gap < 12.0) {
						recap_end = p_end - 0.25;
						break;
					}
				}
			}

			if (recap_end >= 14.0 && recap_end <= 150.0) {
				intro_windows_.push_back({ 0.0, recap_end, 160.0, true, true, false });
				platform::log("player: detected Recap window [0.0s - %.1fs] from subtitle cues", recap_end);
			}
		}
	}

	if (!intro_windows_.empty()) {
		std::sort(intro_windows_.begin(), intro_windows_.end(), [](const IntroWindow &a, const IntroWindow &b) {
			if (std::fabs(a.start - b.start) > 4.0) return a.start < b.start;
			return a.score > b.score;
		});
		const double cur_pos = pending_seek_ >= 0 ? pending_seek_ : (player_ ? player_->position() : 0.0);
		sync_active_intro_window(cur_pos);
		platform::log("player: active skip window [%.1fs - %.1fs] (%s, %zu total windows)",
				intro_start_, intro_end_, intro_is_recap_ ? "Recap" : "Intro", intro_windows_.size());
	}
}

void PlayerScreen::fetch_intro_cues_if_needed() {
	if (!is_series_episode() || intro_cues_requested_ || addon_subs_.empty()) return;
	int best = -1;
	for (int i = 0; i < (int)addon_subs_.size(); i++) {
		if (!pref_sub_lang_.empty() && pref_sub_lang_ != "off" && same_language(addon_subs_[i].lang, pref_sub_lang_)) {
			best = i;
			break;
		}
	}
	if (best < 0) {
		for (int i = 0; i < (int)addon_subs_.size(); i++) {
			if (same_language(addon_subs_[i].lang, "eng")) {
				best = i;
				break;
			}
		}
	}
	if (best < 0) best = 0;
	intro_cues_requested_ = true;
	const SubtitleItem item = addon_subs_[best];
	std::weak_ptr<int> alive = alive_;
	const std::string expected_vid = args_.video_id;
	http::get(item.url, [this, alive, expected_vid, lang = item.lang](http::Response &res) {
		if (alive.expired() || args_.video_id != expected_vid || !res.ok()) return;
		try {
			std::vector<SubtitleCue> cues;
			if (!parse_subtitles(to_utf8(res.body, lang), cues) || cues.empty()) return;
			intro_cues_ = std::move(cues);
			analyze_cues_for_intro(intro_cues_);
		} catch (const std::bad_alloc &) {
			platform::log("player: intro subtitle parsing ran out of memory");
		}
	}, {}, 2);
}

void PlayerScreen::fetch_intro_timestamps() {
	intro_available_ = false;
	intro_verified_ = false;
	intro_is_recap_ = false;
	intro_from_api_ = false;
	intro_duration_known_ = false;
	chapters_adopted_ = false;
	intro_cues_requested_ = false;
	intro_skipped_ = false;
	active_window_idx_ = -1;
	intro_cues_.clear();
	intro_windows_.clear();
	intro_start_ = 0.0;
	intro_end_ = 0.0;
	intro_duration_ = 30.0;
	if (!is_series_episode()) return;

	std::string imdb_id = args_.meta_id;
	int season = 0, episode = 0;
	if (args_.has_meta) {
		if (!args_.meta.imdb_id.empty()) imdb_id = args_.meta.imdb_id;
		if (const Video *v = args_.meta.find_video(args_.video_id)) {
			season = v->season;
			episode = v->episode;
		}
	}
	if (!args_.video_id.empty()) {
		char id_buf[64] = {};
		int s = 0, e = 0;
		if (sscanf(args_.video_id.c_str(), "%63[^:]:%d:%d", id_buf, &s, &e) == 3) {
			if (imdb_id.compare(0, 2, "tt") != 0) imdb_id = id_buf;
			if (season <= 0) season = s;
			if (episode <= 0) episode = e;
		}
	}
	const size_t colon = imdb_id.find(':');
	if (colon != std::string::npos) imdb_id = imdb_id.substr(0, colon);
	if (imdb_id.compare(0, 2, "tt") != 0 || season <= 0 || episode <= 0) return;

	const std::string url = "https://api.introdb.app/intro?imdb_id=" + uri_encode(imdb_id) +
			"&season=" + std::to_string(season) + "&episode=" + std::to_string(episode);
	const std::string tidb_url = "https://api.theintrodb.org/v1/media?imdb_id=" + uri_encode(imdb_id) +
			"&season=" + std::to_string(season) + "&episode=" + std::to_string(episode);
	std::weak_ptr<int> alive = alive_;
	const std::string expected_vid = args_.video_id;

	// Query both IntroDB and TheIntroDB in parallel so whichever returns Recap/Intro windows applies immediately
	http::get(url, [this, alive, expected_vid, imdb_id](http::Response &res) {
		if (alive.expired() || args_.video_id != expected_vid) return;
		if (res.ok()) {
			std::string err;
			const Json j = Json::parse(res.body, &err);
			std::vector<IntroWindow> found;
			if (err.empty()) {
				for (const introdb::Window &w : introdb::parse_windows(j)) {
					found.push_back({ w.start_sec, w.end_sec, w.recap ? 210.0 : 220.0, true, w.recap, false });
				}
			}
			if (!found.empty()) {
				merge_intro_windows(found, true);
				return;
			}
		}

		// Secondary duration hint: query S1E1 on IntroDB only to learn show's theme length (never blindly sets popup)
		if (intro_duration_known_) return;
		const std::string fallback_url = "https://api.introdb.app/intro?imdb_id=" + uri_encode(imdb_id) + "&season=1&episode=1";
		http::get(fallback_url, [this, alive, expected_vid](http::Response &res2) {
			if (alive.expired() || args_.video_id != expected_vid || !res2.ok() || intro_duration_known_) return;
			std::string err2;
			const Json j2 = Json::parse(res2.body, &err2);
			if (err2.empty()) {
				for (const introdb::Window &w : introdb::parse_windows(j2)) {
					const double dur = w.end_sec - w.start_sec;
					if (!w.recap && dur >= 10.0 && dur <= 120.0) {
						intro_duration_ = dur;
						intro_duration_known_ = true;
						if (!addon_cues_.empty()) analyze_cues_for_intro(addon_cues_);
						else if (!intro_cues_.empty()) analyze_cues_for_intro(intro_cues_);
						break;
					}
				}
			}
		}, {}, 1);
	}, {}, 2);

	http::get(tidb_url, [this, alive, expected_vid](http::Response &res_t) {
		if (alive.expired() || args_.video_id != expected_vid || !res_t.ok()) return;
		std::string err_t;
		const Json jt = Json::parse(res_t.body, &err_t);
		std::vector<IntroWindow> found;
		if (err_t.empty()) {
			for (const introdb::Window &w : introdb::parse_windows(jt)) {
				found.push_back({ w.start_sec, w.end_sec, w.recap ? 210.0 : 220.0, true, w.recap, false });
			}
		}
		if (!found.empty()) {
			merge_intro_windows(found, true);
		}
	}, {}, 2);
}

bool PlayerScreen::is_intro_active() const {
	if (!is_series_episode() || !intro_available_ || intro_skipped_ || autoplay_active_ || still_watching_open_ || menu_open_ || !player_) {
		return false;
	}
	const VideoPlayer::State st = player_->state();
	if (st != VideoPlayer::PLAYING && st != VideoPlayer::PAUSED) return false;
	const double dur = player_->duration();
	if (dur > 0.0 && dur < 240.0) return false;
	const double pos = pending_seek_ >= 0 ? pending_seek_ : player_->position();
	if (!introdb::should_offer_skip_intro(intro_resumed_, intro_resume_position_, pos)) return false;
	return pos >= intro_start_ && pos < (intro_end_ - 0.5);
}

void PlayerScreen::skip_intro() {
	if (args_.external) return;
	if (!player_) return;
	const double pos = pending_seek_ >= 0 ? pending_seek_ : player_->position();
	sync_active_intro_window(pos);
	double target = -1.0;
	bool skipped_recap = intro_is_recap_;

	// 1. If we have a verified Recap or Intro window [intro_start_, intro_end_] and pos is inside or just before it,
	// jump directly to intro_end_ so ONLY the remaining seconds (intro_end_ - pos) are skipped!
	if (intro_verified_ && pos >= intro_start_ - 8.0 && pos < intro_end_) {
		target = intro_end_;
	}

	// 2. If not yet verified (e.g. user pressed [L1] during an unverified opening Recap or Intro),
	// inspect loaded subtitle cues to find the exact end of the current music gap OR the end of the Recap dialogue!
	if (target < 0.0) {
		const std::vector<SubtitleCue> &cues = !addon_cues_.empty() ? addon_cues_ : intro_cues_;
		if (!cues.empty()) {
			// 2a. Check for a non-dialogue theme/music gap >= 10s enclosing or just after pos
			for (size_t i = 0; i < cues.size(); i++) {
				if (is_watermark_cue(cues[i].text) || is_music_or_theme_cue(cues[i].text)) continue;
				if (cues[i].start > pos + 0.4 && cues[i].start <= pos + 105.0) {
					double prev_spoken_end = 0.0;
					for (int k = (int)i - 1; k >= 0; k--) {
						if (!is_watermark_cue(cues[k].text) && !is_music_or_theme_cue(cues[k].text)) {
							prev_spoken_end = cues[k].end;
							break;
						}
					}
					if (prev_spoken_end <= pos + 4.0 && (cues[i].start - prev_spoken_end) >= 10.5) {
						target = cues[i].start - 0.25;
						break;
					}
				}
			}
			// 2b. If no 10.5s silence gap is right here and pos < 110s, the user is skipping a spoken Recap ("Previously on..."):
			// find the scene-transition pause (largest dialogue gap >= 2.0s) between [max(pos + 6, 16), min(pos + 105, 135)]
			if (target < 0.0 && pos < 110.0) {
				std::vector<SubtitleCue> spoken;
				for (const SubtitleCue &c : cues) {
					if (c.start > 160.0) break;
					if (!is_watermark_cue(c.text) && !is_music_or_theme_cue(c.text)) spoken.push_back(c);
				}
				double best_gap_score = -1.0;
				double best_gap_end = -1.0;
				const double min_end = std::max(pos + 6.0, 15.0);
				const double max_end = std::min(pos + 110.0, 140.0);
				for (size_t i = 0; i + 1 < spoken.size(); i++) {
					const double g_start = spoken[i].end;
					const double g_end = spoken[i + 1].start;
					if (g_start < min_end || g_start > max_end) continue;
					if (is_recap_phrase(spoken[i].text)) continue;
					const double gap = g_end - g_start;
					if (gap < 2.0) continue;
					double score = gap * 10.0;
					if (g_start >= 22.0 && g_start <= 95.0) score += 20.0;
					if (score > best_gap_score) {
						best_gap_score = score;
						best_gap_end = g_end - 0.25;
					}
				}
				if (best_gap_end > pos + 4.0) {
					target = best_gap_end;
					skipped_recap = true;
				}
			}
		}
	}

	// 3. Check if the container has a chapter boundary ending after pos
	if (target < 0.0) {
		const double ch_end = player_->chapter_end_after(pos);
		if (ch_end > pos + 1.0 && ch_end <= pos + 120.0) {
			target = ch_end - 0.2;
		}
	}

	// 4. Fallback: jump to the endpoint of the active window (so waiting t seconds before pressing [L1]
	// skips only intro_end_ - pos, NEVER pos + 30s).
	if (target < 0.0) {
		if (pos >= intro_start_ && pos < intro_end_) {
			target = intro_end_;
		} else {
			const double step = (intro_duration_ >= 10.0 && intro_duration_ <= 95.0) ? intro_duration_ : 30.0;
			target = (pos < step) ? step : (pos + step);
		}
	}

	target = std::max(pos + 1.0, target);
	if (player_->duration() > 0.0) {
		target = std::min(target, std::max(0.0, player_->duration() - 5.0));
	}
	const int skipped_sec = std::max(1, (int)std::round(target - pos));

	// Mark only the current window as skipped so if the user skipped a Recap at 0:00,
	// the Opening Theme Intro window later in the episode will still activate!
	if (active_window_idx_ >= 0 && active_window_idx_ < (int)intro_windows_.size()) {
		intro_windows_[active_window_idx_].skipped = true;
	}
	intro_skipped_ = true;
	pending_seek_ = -1;
	player_->seek(target);
	stremio().player_seeked((int64_t)(target * 1000), (int64_t)(player_->duration() * 1000));
	sync_active_intro_window(target);

	char buf[64];
	snprintf(buf, sizeof(buf), "Skipped %s (+%ds) \xE2\x8F\xAD", skipped_recap ? "Recap" : "Intro", skipped_sec);
	toast_.show(buf);
}

void PlayerScreen::draw_skip_intro(Renderer &r) {
	if (!is_intro_active()) return;
	const double pos = pending_seek_ >= 0 ? pending_seek_ : player_->position();
	const int rem_sec = std::max(1, (int)std::ceil(intro_end_ - pos));

	const float btn_w = S(250), btn_h = S(44);
	const float bx = W - btn_w - S(48);
	const float by = H - S(96) - overlay_ * S(132);
	const float R = theme::RADIUS_SELECTOR;

	ui::glass_panel(r, bx, by, btn_w, btn_h, R, theme::BASE_200, 0.96f, theme::PRIMARY);

	char lbl[64];
	snprintf(lbl, sizeof(lbl), "X  Skip %s  %ds", intro_is_recap_ ? "Recap" : "Intro", rem_sec);
	const float tw = fonts_.body.measure(lbl);
	r.text(fonts_.body, lbl, bx + (btn_w - tw) * 0.5f, by + btn_h * 0.5f + S(5), theme::BASE_CONTENT);

	// Mini progress indicator along the bottom inside the button showing recap/intro progress
	const double span = std::max(1.0, intro_end_ - intro_start_);
	const float prog = (float)std::clamp((pos - intro_start_) / span, 0.0, 1.0);
	ui::progress(r, bx + S(18), by + btn_h - S(10), btn_w - S(36), S(4), prog);
}

void PlayerScreen::exit() {
	if (session_) {
		session_ = false;
		stremio().player_stop();
	}
	nav_.pop();
}

void PlayerScreen::check_next_episode() {
	prev_episode_ = nullptr;
	next_episode_ = nullptr;
	if (args_.external || !is_series_episode() || !args_.has_meta) return;
	next_episode_ = args_.meta.next_video(args_.video_id, platform::unix_time());

	// Also locate the previous episode in args_.meta.videos so the user can step back with [L1]
	const Video *cur = args_.meta.find_video(args_.video_id);
	if (!cur) return;
	const Video *best_prev = nullptr;
	for (const Video &v : args_.meta.videos) {
		if (v.season <= 0 || v.id == cur->id) continue;
		if (v.season < cur->season || (v.season == cur->season && v.episode < cur->episode)) {
			if (!best_prev || v.season > best_prev->season ||
					(v.season == best_prev->season && v.episode > best_prev->episode)) {
				best_prev = &v;
			}
		}
	}
	prev_episode_ = best_prev;
}

void PlayerScreen::trigger_autoplay(double countdown_seconds) {
	if (args_.external || !next_episode_) {
		exit();
		return;
	}
	autoplay_active_ = true;
	autoplay_countdown_ = countdown_seconds;
	autoplay_total_countdown_ = countdown_seconds;
	autoplay_loading_ = false;
	autoplay_manual_advance_ = false;
	next_streams_.clear();

	std::weak_ptr<int> alive = alive_;
	const std::string requested_id = next_episode_->id;
	stremio().request_streams(args_.type, requested_id, [this, alive, requested_id](const std::string &, std::vector<StreamItem> &streams, const std::string &) {
		if (alive.expired() || !next_episode_ || next_episode_->id != requested_id) return;
		for (auto &s : streams) {
			if (!s.playable_url().empty()) next_streams_.push_back(s);
		}
	}, []() {});
}

void PlayerScreen::cancel_autoplay() {
	autoplay_active_ = false;
	autoplay_countdown_ = 0;
	autoplay_loading_ = false;
	autoplay_dismissed_ = true;
	autoplay_manual_advance_ = false;
	next_streams_.clear();
}

void PlayerScreen::open_still_watching_prompt() {
	autoplay_active_ = false;
	autoplay_countdown_ = 0;
	autoplay_loading_ = false;
	still_watching_open_ = true;
	still_watching_choice_ = 0; // default focused on "Continue Watching"
	still_watching_total_ = (double)std::max(15, theme::still_watching_timeout_sec());
	still_watching_timer_ = still_watching_total_;
	still_watching_screensaver_fired_ = false;
	if (player_ && player_->state() == VideoPlayer::PLAYING) {
		player_->pause();
	}
}

void PlayerScreen::advance_or_prompt_next_episode(bool manual_accept) {
	if (!next_episode_) {
		exit();
		return;
	}
	if (manual_accept) {
		// User actively pressed Cross on the controller: reset consecutive unattended counter
		episodes_watched_in_row_ = 0;
		fetch_next_streams_and_play();
		return;
	}
	episodes_watched_in_row_++;
	if (theme::still_watching_enabled() && episodes_watched_in_row_ >= theme::still_watching_episodes()) {
		open_still_watching_prompt();
		return;
	}
	fetch_next_streams_and_play();
}

void PlayerScreen::fetch_next_streams_and_play() {
	if (args_.external) return;
	autoplay_active_ = true;
	autoplay_countdown_ = 0;
	autoplay_loading_ = true;

	auto pick_stream = [this]() -> const StreamItem * {
		if (next_streams_.empty()) return nullptr;
		// 1. Try matching add-on
		for (const auto &s : next_streams_) {
			if (!args_.stream.addon_name.empty() && s.addon_name == args_.stream.addon_name && !s.playable_url().empty()) {
				return &s;
			}
		}
		// 2. Try matching quality (1080p / 720p / 480p)
		const std::string cur = args_.stream.name + " " + args_.stream.description;
		const char *tags[] = { "1080p", "720p", "480p" };
		for (const char *t : tags) {
			if (cur.find(t) != std::string::npos) {
				for (const auto &s : next_streams_) {
					const std::string s_desc = s.name + " " + s.description;
					if (s_desc.find(t) != std::string::npos && !s.playable_url().empty()) {
						return &s;
					}
				}
			}
		}
		// 3. Fallback to first playable
		for (const auto &s : next_streams_) {
			if (!s.playable_url().empty()) return &s;
		}
		return nullptr;
	};

	const StreamItem *chosen = pick_stream();
	if (chosen) {
		play_next_stream(*chosen);
		return;
	}

	std::weak_ptr<int> alive = alive_;
	const std::string requested_id = next_episode_->id;
	stremio().request_streams(args_.type, requested_id, [this, alive, requested_id](const std::string &, std::vector<StreamItem> &streams, const std::string &) {
		if (alive.expired() || !autoplay_active_ || !next_episode_ || next_episode_->id != requested_id) return;
		for (auto &s : streams) {
			if (!s.playable_url().empty()) next_streams_.push_back(s);
		}
	}, [this, alive, requested_id, pick_stream]() {
		if (alive.expired() || !autoplay_active_ || !next_episode_ || next_episode_->id != requested_id) return;
		const StreamItem *stream = pick_stream();
		if (stream) {
			play_next_stream(*stream);
		} else {
			toast_.show("No playable stream for next episode", true);
			exit();
		}
	});
}

void PlayerScreen::fetch_prev_streams_and_play() {
	if (args_.external) return;
	if (!prev_episode_) return;
	const Video *target_ep = prev_episode_;
	toast_.show("Loading Previous Episode: " + MetaItem::video_label(*target_ep) + " \xE2\x8F\xAE");
	auto collected = std::make_shared<std::vector<StreamItem>>();
	std::weak_ptr<int> alive = alive_;
	const std::string requested_id = target_ep->id;
	stremio().request_streams(args_.type, requested_id,
			[alive, collected](const std::string &, std::vector<StreamItem> &streams, const std::string &) {
				if (alive.expired()) return;
				for (auto &s : streams) {
					if (!s.playable_url().empty()) collected->push_back(s);
				}
			},
			[this, alive, target_ep, collected]() {
				if (alive.expired()) return;
				if (collected->empty()) {
					toast_.show("No playable stream found for previous episode", true);
					return;
				}
				const StreamItem *chosen = &(*collected)[0];
				for (const auto &s : *collected) {
					if (!args_.stream.addon_name.empty() && s.addon_name == args_.stream.addon_name) {
						chosen = &s;
						break;
					}
				}
				play_episode_stream(target_ep, *chosen, false);
			});
}

void PlayerScreen::play_next_stream(const StreamItem &stream) {
	play_episode_stream(next_episode_, stream,
			player_ && player_->state() == VideoPlayer::ENDED);
}

void PlayerScreen::play_episode_stream(const Video *ep, const StreamItem &stream, bool mark_current_watched) {
	if (args_.external || !ep) return;
	autoplay_active_ = false;
	autoplay_loading_ = false;
	autoplay_triggered_ = false;
	autoplay_dismissed_ = false;
	still_watching_open_ = false;
	saved_resume_pos_ = -1.0;

	// Mark the episode we just finished / advanced past as Watched so backing out to DetailsScreen
	// shows all completed episodes with their Watched checkmarks and focuses the active episode!
	if (mark_current_watched && args_.has_meta && !args_.video_id.empty()) {
		stremio().set_watched(args_.meta, args_.video_id, true);
	}

	if (session_) {
		session_ = false;
		stremio().player_stop();
	}

	args_.stream = stream;
	args_.video_id = ep->id;
	args_.subtitle = MetaItem::video_label(*ep);

	const int64_t resume_ms = stremio().player_start(args_.meta_id, args_.video_id, args_.has_meta ? &args_.meta : nullptr);
	intro_resumed_ = resume_ms > 15000;
	intro_resume_position_ = resume_ms / 1000.0;
	session_ = true;
	platform::log("player: switching to episode %s (%s)", args_.subtitle.c_str(), urls::for_log(args_.stream.playable_url()).c_str());

	player_.reset();
	player_ = VideoPlayer::create();
	images::trim_vram(24);
	player_->set_volume(volume_);
	player_->set_speed(current_speed());
	player_->open(args_.stream.playable_url(), args_.stream.request_headers, resume_ms / 1000.0);
	fetch_sponsor_segments(resume_ms <= 250);
	last_state_ = VideoPlayer::IDLE;
	overlay_timer_ = OVERLAY_HIDE;
	show_overlay();

	addon_subs_.clear();
	sub_options_.clear();
	audio_tracks_.clear();
	sub_kind_ = SubtitleOption::OFF;
	sub_id_ = -1;
	addon_cues_.clear();
	addon_cues_for_ = -1;
	audio_auto_done_ = false;
	pending_seek_ = -1;
	seek_timer_ = 0;
	rebuild_subtitle_options();

	toast_.show("Playing " + args_.subtitle);
	check_next_episode();
	fetch_intro_timestamps();

	std::weak_ptr<int> alive = alive_;
	const std::string expected_vid = args_.video_id;
	const std::string type = args_.type.empty() ? "movie" : args_.type;
	stremio().request_subtitles(type, args_.video_id, &args_.stream, [this, alive, expected_vid](std::vector<SubtitleItem> &subs) {
		if (alive.expired() || args_.video_id != expected_vid) return;
		for (SubtitleItem &s : subs) addon_subs_.push_back(s);
		rebuild_subtitle_options();
		auto_select();
		fetch_intro_cues_if_needed();
	});
}

void PlayerScreen::draw_autoplay(Renderer &r) {
	if (!autoplay_active_ || !next_episode_) return;
	const float card_w = S(500), card_h = S(132);
	const float cx = W - card_w - S(60), cy = H - card_h - S(60);
	const float R = theme::RADIUS_FIELD;

	ui::glass_panel(r, cx, cy, card_w, card_h, R, theme::BASE_200, 0.96f, theme::PRIMARY);

	const float image_x = cx + S(14), image_y = cy + S(14);
	const float image_w = S(142), image_h = S(80);
	const Texture thumbnail = next_episode_->thumbnail.empty()
			? Texture() : images::get(next_episode_->thumbnail);
	r.rounded_rect(image_x, image_y, image_w, image_h, S(8), theme::BASE_300);
	if (thumbnail.valid()) r.image(thumbnail, image_x, image_y, image_w, image_h);

	const float text_x = image_x + image_w + S(16);
	const float text_w = cx + card_w - S(16) - text_x;
	const std::string ep_label = MetaItem::video_label(*next_episode_);
	r.text(fonts_.card_title, fonts_.card_title.ellipsize(ep_label, text_w),
			text_x, cy + S(42), theme::BASE_CONTENT);

	const float play_w = S(112), play_h = S(34);
	const float play_x = text_x, play_y = cy + S(70);
	r.rounded_rect(play_x, play_y, play_w, play_h, play_h / 2, theme::PRIMARY);
	r.text(fonts_.small, "X  Play", play_x + S(18), play_y + S(24), theme::PRIMARY_CONTENT);
	r.text(fonts_.small, "\xE2\x97\x8B  Cancel", play_x + play_w + S(14), play_y + S(24), theme::BASE_CONTENT_MUTED);
}

void PlayerScreen::draw_still_watching(Renderer &r) {
	if (!still_watching_open_) return;

	r.rect(0, 0, W, H, rgb(0x000000, 0.78f));

	const float mw = S(780), mh = S(390);
	const float mx = (W - mw) * 0.5f, my = (H - mh) * 0.5f;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, mx, my, mw, mh, R, theme::BASE_200, 0.98f, theme::PRIMARY);

	char badge_buf[64];
	snprintf(badge_buf, sizeof(badge_buf), "STILL WATCHING CHECK  \xC2\xB7  %d EPISODES IN A ROW",
			episodes_watched_in_row_);
	ui::badge(r, fonts_.small, badge_buf, mx + S(36), my + S(28), theme::PRIMARY, theme::PRIMARY_CONTENT);

	r.text(fonts_.page_header, "Are you still watching?", mx + S(36), my + S(96), theme::BASE_CONTENT);

	std::string sub_line = args_.title;
	if (next_episode_) {
		sub_line += (sub_line.empty() ? "Up next: " : "  \xC2\xB7  Up next: ") + MetaItem::video_label(*next_episode_);
	}
	r.text(fonts_.body, fonts_.body.ellipsize(sub_line, mw - S(72)), mx + S(36), my + S(138), theme::BASE_CONTENT_MUTED);

	const int rem_sec = std::max(0, (int)std::ceil(still_watching_timer_));
	char timer_buf[128];
	snprintf(timer_buf, sizeof(timer_buf),
			"Low-brightness wallpaper screensaver starts in %d s if no option is picked", rem_sec);
	r.text(fonts_.small, timer_buf, mx + S(36), my + S(182), theme::WARNING);

	const float bar_w = mw - S(72);
	const float progress = still_watching_total_ > 0.0
			? (float)std::clamp(1.0 - (still_watching_timer_ / still_watching_total_), 0.0, 1.0)
			: 1.0f;
	ui::progress(r, mx + S(36), my + S(198), bar_w, S(8), progress);

	// Two side-by-side option buttons: Continue Watching vs Stop Watching / Browse
	const float btn_y = my + S(236);
	const float btn_h = S(64);
	const float btn_gap = S(24);
	const float btn_w = (bar_w - btn_gap) * 0.5f;

	const char *labels[2] = { "Continue Watching", "Stop Watching / Browse" };
	for (int i = 0; i < 2; i++) {
		const float bx = mx + S(36) + i * (btn_w + btn_gap);
		const bool sel = (still_watching_choice_ == i);
		ui::begin_focus(r, bx, btn_y, btn_w, btn_h, theme::RADIUS_FIELD, sel ? 1.0f : 0.0f, 1.03f,
				i == 0 ? theme::PRIMARY : theme::ACCENT);
		r.rounded_rect(bx, btn_y, btn_w, btn_h, theme::RADIUS_FIELD,
				sel ? (i == 0 ? theme::PRIMARY : theme::BASE_300) : theme::BASE_100);
		const float tw = fonts_.card_title.measure(labels[i]);
		r.text(fonts_.card_title, labels[i], bx + (btn_w - tw) * 0.5f, btn_y + btn_h * 0.5f + S(8),
				sel && i == 0 ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);
		ui::end_focus(r, bx, btn_y, btn_w, btn_h, theme::RADIUS_FIELD, sel ? 1.0f : 0.0f);
	}

	ui::hints(r, fonts_.small,
			{ { "\xE2\x97\x80 \xE2\x96\xB6", "Choose Option" }, { "\xC3\x97", "Confirm" }, { "\xE2\x97\x8B", "Stop & Browse" } },
			mx + S(36), my + mh - S(24));
}

void PlayerScreen::queue_seek(double step) {
	const double duration = player_->duration();
	const double base = pending_seek_ >= 0 ? pending_seek_ : player_->position();
	pending_seek_ = std::max(0.0, base + step);
	if (duration > 0) pending_seek_ = std::min(pending_seek_, duration);
	seek_timer_ = SEEK_APPLY_DELAY;
	show_overlay();
}

// --- Tracks & subtitles ---------------------------------------------------------------

void PlayerScreen::rebuild_subtitle_options() {
	std::vector<SubtitleOption> options;
	SubtitleOption off;
	off.label = "Off";
	options.push_back(off);
	for (const VideoPlayer::Track &t : player_->subtitle_tracks()) {
		SubtitleOption o;
		o.kind = SubtitleOption::EMBEDDED;
		o.id = t.id;
		o.lang = t.lang;
		o.label = t.label;
		o.detail = "In the video";
		options.push_back(o);
	}
	// Add-on subtitles grouped by language: the preferred language first, then
	// alphabetically; numbered within each language.
	std::vector<int> order(addon_subs_.size());
	for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
	auto rank = [this](int i) {
		const std::string &lang = addon_subs_[i].lang;
		const int group = same_language(lang, pref_sub_lang_) ? 0 : same_language(lang, "eng") ? 1 : 2;
		return std::make_pair(group, language_name(lang));
	};
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return rank(a) < rank(b); });
	std::map<std::string, int> count;
	for (int i : order) {
		const SubtitleItem &s = addon_subs_[i];
		SubtitleOption o;
		o.kind = SubtitleOption::ADDON;
		o.id = i;
		o.lang = s.lang;
		const std::string name = language_name(s.lang);
		o.label = name + " " + std::to_string(++count[name]);
		o.detail = s.addon_name + (s.release.empty() ? "" : " \xC2\xB7 " + s.release);
		options.push_back(o);
	}
	sub_options_.swap(options);
	columns_[0].selected = std::min(columns_[0].selected, (int)sub_options_.size() - 1);
}

void PlayerScreen::choose_subtitle(const SubtitleOption &option, bool remember) {
	sub_kind_ = option.kind;
	sub_id_ = option.id;
	player_->set_subtitle_track(option.kind == SubtitleOption::EMBEDDED ? option.id : -1);
	if (remember) {
		user_chose_subtitles_ = true;
		pref_sub_lang_ = option.kind == SubtitleOption::OFF ? "off" : option.lang;
		write_pref(PREF_SUB, pref_sub_lang_);
	}
	if (option.kind != SubtitleOption::ADDON || addon_cues_for_ == option.id) return;
	// Download and parse the add-on's file.
	addon_cues_.clear();
	addon_cues_for_ = -1;
	const SubtitleItem item = addon_subs_[option.id];
	const int index = option.id;
	if (remember) toast_.show("Loading subtitles\xE2\x80\xA6");
	std::weak_ptr<int> alive = alive_;
	const std::string expected_vid = args_.video_id;
	http::get(item.url, [this, alive, expected_vid, index, lang = item.lang](http::Response &res) {
		if (alive.expired() || args_.video_id != expected_vid || sub_kind_ != SubtitleOption::ADDON || sub_id_ != index) return;
		try {
			std::vector<SubtitleCue> cues;
			// Files in legacy encodings (Windows-1256 Arabic, GBK Chinese...)
			// are decoded by the subtitle's language.
			if (!res.ok() || !parse_subtitles(to_utf8(res.body, lang), cues)) {
				platform::log("player: subtitles failed (%s, HTTP %d)", res.error.c_str(), res.status);
				toast_.show("Couldn't load these subtitles", true);
				return;
			}
			addon_cues_.swap(cues);
			addon_cues_for_ = index;
			toast_.hide();
			platform::log("player: %zu subtitle cues", addon_cues_.size());
			analyze_cues_for_intro(addon_cues_);
		} catch (const std::bad_alloc &) {
			platform::log("player: subtitle parsing ran out of memory");
			try {
				toast_.show("Subtitle error", true);
			} catch (const std::bad_alloc &) {
				platform::log("player: unable to display subtitle error");
			}
		}
	}, {}, 2);
}

void PlayerScreen::choose_audio(int track, bool remember) {
	player_->set_audio_track(track);
	if (!remember) return;
	user_chose_audio_ = true;
	for (const VideoPlayer::Track &t : audio_tracks_) {
		if (t.id == track && !t.lang.empty()) {
			pref_audio_lang_ = t.lang;
			write_pref(PREF_AUDIO, t.lang);
		}
	}
}

// Picks the remembered languages once tracks / add-on subtitles are known.
void PlayerScreen::auto_select() {
	if (!user_chose_audio_ && !audio_auto_done_ && !audio_tracks_.empty()) {
		audio_auto_done_ = true;
		for (const VideoPlayer::Track &t : audio_tracks_) {
			if (same_language(t.lang, pref_audio_lang_)) {
				if (t.id != player_->audio_track()) choose_audio(t.id, false);
				break;
			}
		}
	}
	if (user_chose_subtitles_ || pref_sub_lang_.empty() || pref_sub_lang_ == "off") return;
	if (sub_kind_ == SubtitleOption::EMBEDDED) return; // an embedded track wins over add-ons
	for (const SubtitleOption &o : sub_options_) {
		if (o.kind == SubtitleOption::EMBEDDED && same_language(o.lang, pref_sub_lang_)) {
			choose_subtitle(o, false);
			return;
		}
	}
	if (sub_kind_ == SubtitleOption::ADDON) return;
	for (const SubtitleOption &o : sub_options_) {
		if (o.kind == SubtitleOption::ADDON && same_language(o.lang, pref_sub_lang_)) {
			choose_subtitle(o, false);
			return;
		}
	}
}

void PlayerScreen::update_menu(uint32_t pressed) {
	const int count[2] = { (int)sub_options_.size(), (int)audio_tracks_.size() };
	Column &col = columns_[menu_column_];
	if (pressed & platform::BUTTON_UP) col.selected = std::max(0, col.selected - 1);
	if (pressed & platform::BUTTON_DOWN) col.selected = std::min(count[menu_column_] - 1, col.selected + 1);
	if ((pressed & platform::BUTTON_LEFT) && menu_column_ == 1) menu_column_ = 0;
	if ((pressed & platform::BUTTON_RIGHT) && menu_column_ == 0 && count[1] > 0) menu_column_ = 1;
	if (pressed & platform::BUTTON_ACCEPT) {
		if (menu_column_ == 0 && col.selected < count[0]) {
			choose_subtitle(sub_options_[col.selected], true);
		} else if (menu_column_ == 1 && col.selected < count[1]) {
			choose_audio(audio_tracks_[col.selected].id, true);
		}
	}
	if (pressed & platform::BUTTON_L1) {
		theme::step_subtitle_delay(-0.1f);
		char b[48]; snprintf(b, sizeof(b), "Subtitle delay: %+.1fs", theme::subtitle_delay_seconds());
		toast_.show(b);
	}
	if (pressed & platform::BUTTON_R1) {
		theme::step_subtitle_delay(0.1f);
		char b[48]; snprintf(b, sizeof(b), "Subtitle delay: %+.1fs", theme::subtitle_delay_seconds());
		toast_.show(b);
	}
	if (pressed & platform::BUTTON_L2) {
		step_speed(-1);
	}
	if (pressed & platform::BUTTON_R2) {
		step_speed(1);
	}
	if (pressed & platform::BUTTON_SQUARE) {
		theme::step_subtitle_size(1);
		toast_.show(std::string("Subtitle Size: ") + theme::subtitle_size_name(theme::subtitle_size_index()));
	}
	if (pressed & platform::BUTTON_TRIANGLE) {
		theme::step_subtitle_vertical_offset(2);
		char b[64];
		snprintf(b, sizeof(b), "Subtitle Vertical Offset: %d%%", theme::subtitle_vertical_offset_pct());
		toast_.show(b);
	}
	if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) menu_open_ = false;
}

// --- Frame ---------------------------------------------------------------------------

void PlayerScreen::update(double dt, uint32_t pressed) {
	if (still_watching_open_) {
		player_->update();
		if (player_->state() == VideoPlayer::PLAYING) {
			player_->pause();
		}
		if (!screensaver::is_active()) {
			if (still_watching_screensaver_fired_) {
				// User just woke up from the screensaver; give them a fresh countdown
				still_watching_total_ = (double)std::max(15, theme::still_watching_timeout_sec());
				still_watching_timer_ = still_watching_total_;
				still_watching_screensaver_fired_ = false;
			}
			if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_UP)) {
				still_watching_choice_ = 0;
			}
			if (pressed & (platform::BUTTON_RIGHT | platform::BUTTON_DOWN)) {
				still_watching_choice_ = 1;
			}
			if (pressed & platform::BUTTON_BACK) {
				still_watching_open_ = false;
				exit();
				return;
			}
			if (pressed & platform::BUTTON_ACCEPT) {
				if (still_watching_choice_ == 0) {
					still_watching_open_ = false;
					episodes_watched_in_row_ = 0;
					fetch_next_streams_and_play();
					return;
				} else {
					still_watching_open_ = false;
					exit();
					return;
				}
			}
			still_watching_timer_ = std::max(0.0, still_watching_timer_ - dt);
			if (still_watching_timer_ <= 0.0) {
				still_watching_screensaver_fired_ = true;
				screensaver::trigger();
			}
		}
		toast_.update(dt);
		return;
	}

	if (autoplay_active_) {
		if (pressed & platform::BUTTON_ACCEPT) {
			fetch_next_streams_and_play();
			toast_.show("Playing next episode");
			return;
		}
		if (autoplay_countdown_ > 0) {
			autoplay_countdown_ -= dt;
			if (pressed & platform::BUTTON_BACK) {
				cancel_autoplay(); // Dismiss overlay and keep watching credits
			} else if (autoplay_countdown_ <= 0) {
				autoplay_countdown_ = 0;
			}
		} else if (autoplay_loading_ || autoplay_active_) {
			if (pressed & platform::BUTTON_BACK) {
				const bool stream_is_loading = autoplay_loading_;
				cancel_autoplay();
				if (stream_is_loading) {
					exit();
					return;
				}
			}
		}
	}

	player_->update();
	const VideoPlayer::State state = player_->state();

	// Autoplay trigger during credits: ~40s before end of episode
	if (autoplay_enabled_ && next_episode_ != nullptr && !autoplay_triggered_ && !autoplay_dismissed_ && !autoplay_active_) {
		const double pos = player_->position();
		const double dur = player_->duration();
		const double popup_dur = (double)theme::next_video_popup_duration();
		if (dur > (popup_dur + 5.0) && pos >= (dur - (popup_dur + 20.0)) && pos > 0) {
			autoplay_triggered_ = true;
			trigger_autoplay(popup_dur);
		}
	}

	if (state != last_state_) {
		platform::log("player: state %d%s%s", (int)state, state == VideoPlayer::FAILED ? " - " : "", player_->error().c_str());
		last_state_ = state;
		if (state == VideoPlayer::PAUSED) show_overlay();
		if (state == VideoPlayer::ENDED) {
			if (related_resolving_) return;
			const int next = args_.youtube_playlist_index + 1;
			if (args_.external && args_.youtube_playlist_index >= 0 &&
					next < static_cast<int>(args_.youtube_playlist.size())) {
				play_youtube_video(args_.youtube_playlist[static_cast<size_t>(next)], next);
				return;
			}
			const int64_t d = (int64_t)(player_->duration() * 1000);
			if (session_) stremio().player_time_changed(d, d);
			if (session_ && args_.has_meta && !args_.video_id.empty()) {
				stremio().set_watched(args_.meta, args_.video_id, true);
			}
			if (autoplay_enabled_ && next_episode_ != nullptr && !autoplay_dismissed_) {
				const bool manual_advance = autoplay_manual_advance_;
				autoplay_manual_advance_ = false;
				advance_or_prompt_next_episode(manual_advance);
				return;
			}
			exit();
			return;
		}
	}
	// Embedded tracks & chapters appear once the stream is open.
	if (state == VideoPlayer::PLAYING || state == VideoPlayer::PAUSED || state == VideoPlayer::BUFFERING) {
		const std::vector<VideoPlayer::Track> audio = player_->audio_tracks();
		const size_t embedded = player_->subtitle_tracks().size();
		size_t known_embedded = 0;
		for (const SubtitleOption &o : sub_options_) known_embedded += o.kind == SubtitleOption::EMBEDDED;
		if (audio.size() != audio_tracks_.size() || embedded != known_embedded) {
			audio_tracks_ = audio;
			rebuild_subtitle_options();
			auto_select();
		}
		// Adopt embedded MKV/MP4 Recap & Intro chapters once playback metadata is open
		if (!chapters_adopted_ && is_series_episode()) {
			chapters_adopted_ = true;
			std::vector<IntroWindow> chap_windows;
			double rec_s = 0.0, rec_e = 0.0;
			if (player_->recap_range(rec_s, rec_e) && rec_e > rec_s + 6.0) {
				chap_windows.push_back({ rec_s, rec_e, 240.0, true, true, false });
			}
			double ch_s = 0.0, ch_e = 0.0;
			if (player_->intro_range(ch_s, ch_e) && ch_e > ch_s + 8.0) {
				chap_windows.push_back({ ch_s, ch_e, 250.0, true, false, false });
			}
			if (!chap_windows.empty()) {
				merge_intro_windows(chap_windows, false);
			}
		}
		if (!intro_windows_.empty()) {
			const double cur_p = pending_seek_ >= 0 ? pending_seek_ : player_->position();
			bool need_sync = false;
			for (IntroWindow &w : intro_windows_) {
				if (w.skipped && cur_p < std::max(1.5, w.start - 2.0)) {
					w.skipped = false;
					need_sync = true;
				}
			}
			if (intro_skipped_ && cur_p < std::max(1.5, intro_start_ - 2.0)) {
				intro_skipped_ = false;
				need_sync = true;
			}
			if (need_sync || (intro_available_ && (cur_p >= intro_end_ - 0.4 || cur_p < intro_start_ - 4.0))) {
				sync_active_intro_window(cur_p);
			}
		}
	}

	auto open_audio_subs_menu = [&]() {
		menu_open_ = true;
		menu_column_ = 0;
		for (int i = 0; i < (int)sub_options_.size(); i++) {
			if (sub_options_[i].kind == sub_kind_ && (sub_kind_ == SubtitleOption::OFF || sub_options_[i].id == sub_id_)) {
				columns_[0].selected = i;
			}
		}
		for (int i = 0; i < (int)audio_tracks_.size(); i++) {
			if (audio_tracks_[i].id == player_->audio_track()) columns_[1].selected = i;
		}
	};

	if (menu_open_) {
		update_menu(pressed);
	} else if (related_panel_.focused) {
		using player_ui::RelatedInput;
		using player_ui::RelatedResult;
		RelatedResult result = RelatedResult::Handled;
		const int count = static_cast<int>(related_videos_.size());
		if (pressed & (platform::BUTTON_UP | platform::BUTTON_BACK))
			result = related_panel_.input(RelatedInput::UpOrBack, count);
		else if (pressed & platform::BUTTON_LEFT)
			result = related_panel_.input(RelatedInput::Left, count);
		else if (pressed & platform::BUTTON_RIGHT)
			result = related_panel_.input(RelatedInput::Right, count);
		else if (pressed & platform::BUTTON_ACCEPT)
			result = related_panel_.input(RelatedInput::Accept, count);
		if (related_resolving_ && (result == RelatedResult::Closed ||
				(pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT)))) {
			related_resolving_ = false;
			++related_resolve_generation_;
		}
		if (result == RelatedResult::Play) {
			play_related();
		}
		if (pressed) show_overlay();
	} else {
		if (pressed & platform::BUTTON_BACK) {
			if (volume_focused_) {
				volume_focused_ = false;
				show_overlay();
				return;
			}
			exit();
			return;
		}

		const double pos = pending_seek_ >= 0 ? pending_seek_ : player_->position();

		if ((pressed & platform::BUTTON_ACCEPT) && is_intro_active()) {
			skip_intro();
			return;
		}

		// [L1]: Previous Episode (if at start) or Restart from 0:00
		if (pressed & platform::BUTTON_L1) {
			if (args_.external && args_.youtube_playlist_index > 0) {
				const int previous = args_.youtube_playlist_index - 1;
				play_youtube_video(args_.youtube_playlist[static_cast<size_t>(previous)], previous);
				return;
			}
			if (is_series_episode() && prev_episode_ != nullptr && pos < 12.0) {
				episodes_watched_in_row_ = 0;
				fetch_prev_streams_and_play();
				return;
			}
			saved_resume_pos_ = pos;
			pending_seek_ = -1;
			player_->seek(0.0);
			if (session_) stremio().player_seeked(0, (int64_t)(player_->duration() * 1000));
			for (IntroWindow &w : intro_windows_) w.skipped = false;
			intro_skipped_ = false;
			intro_resumed_ = false;
			show_overlay();
			toast_.show("Restarted from 0:00 \xE2\x8F\xAE  (Press \xE2\x96\xB3 to return)");
			return;
		}

		// [R1]: Next Chapter or +60s Skip
		if (pressed & platform::BUTTON_R1) {
			const int next = args_.youtube_playlist_index + 1;
			if (args_.external && args_.youtube_playlist_index >= 0 &&
					next < static_cast<int>(args_.youtube_playlist.size())) {
				play_youtube_video(args_.youtube_playlist[static_cast<size_t>(next)], next);
				return;
			}
			if (state != VideoPlayer::FAILED) {
				const double ch_end = player_->chapter_end_after(pos);
				if (ch_end > pos + 3.0 && ch_end <= pos + 600.0) {
					pending_seek_ = -1;
					player_->seek(ch_end);
					if (session_) stremio().player_seeked((int64_t)(ch_end * 1000), (int64_t)(player_->duration() * 1000));
					show_overlay();
					toast_.show("Skipped to Next Chapter \xE2\x8F\xAD");
				} else {
					queue_seek(60.0);
					toast_.show("Fast Forward +60s \xE2\x8F\xA9");
				}
				return;
			}
		}

		if (state != VideoPlayer::FAILED) {
			// [Cross]: Always toggles Play / Pause immediately and shows overlay
			if (pressed & platform::BUTTON_ACCEPT) {
				if (state == VideoPlayer::PAUSED) {
					player_->play();
					toast_.show("Playing \xE2\x96\xB6");
				} else {
					player_->pause();
					toast_.show("Paused \xE2\x9D\x9A\xE2\x9D\x9A");
				}
				show_overlay();
			}

			// [L2 / R2]: Standard PS4 Fast Rewind (-30s) and Fast Forward (+30s) with hold-to-scrub acceleration
			if (pressed & (platform::BUTTON_L2 | platform::BUTTON_R2)) {
				const double now_t = platform::now();
				if (now_t - last_seek_input_time_ < 0.28) seek_streak_++;
				else seek_streak_ = 1;
				last_seek_input_time_ = now_t;

				const double fstep = (seek_streak_ >= 10) ? 90.0 : (seek_streak_ >= 5) ? 60.0 : 30.0;
				if (pressed & platform::BUTTON_L2) {
					queue_seek(-fstep);
				} else {
					queue_seek(fstep);
				}
			}

			// [Triangle]: Mute/Unmute when Volume slider is focused; otherwise Quick Restart (0:00) <-> Resume position toggle
			if (pressed & platform::BUTTON_TRIANGLE) {
				if (volume_focused_) {
					if (volume_ > 0.005f) {
						prev_volume_ = volume_;
						set_volume_level(0.0f);
						toast_.show("Muted");
					} else {
						set_volume_level(prev_volume_ > 0.05f ? prev_volume_ : 0.8f);
						char buf[32];
						snprintf(buf, sizeof(buf), "Volume %d%%", (int)(volume_ * 100.0f + 0.5f));
						toast_.show(buf);
					}
				} else if (saved_resume_pos_ > 5.0 && pos < 15.0) {
					const double restore = saved_resume_pos_;
					saved_resume_pos_ = -1.0;
					pending_seek_ = -1;
					player_->seek(restore);
					if (session_) stremio().player_seeked((int64_t)(restore * 1000), (int64_t)(player_->duration() * 1000));
					toast_.show("Resumed at " + format_time(restore) + " \xE2\x96\xB6");
				} else if (pos >= 5.0) {
					saved_resume_pos_ = pos;
					pending_seek_ = -1;
					player_->seek(0.0);
					if (session_) stremio().player_seeked(0, (int64_t)(player_->duration() * 1000));
					for (IntroWindow &w : intro_windows_) w.skipped = false;
					intro_skipped_ = false;
					intro_resumed_ = false;
					toast_.show("Restarted from 0:00  \xC2\xB7  Press \xE2\x96\xB3 again to resume at " + format_time(saved_resume_pos_));
				} else {
					// If already near 0:00 with no saved resume point, toggle Mute as convenience
					if (volume_ > 0.005f) {
						prev_volume_ = volume_;
						set_volume_level(0.0f);
						toast_.show("Muted");
					} else {
						set_volume_level(prev_volume_ > 0.05f ? prev_volume_ : 0.8f);
						char buf[32];
						snprintf(buf, sizeof(buf), "Volume %d%%", (int)(volume_ * 100.0f + 0.5f));
						toast_.show(buf);
					}
				}
				show_overlay();
			}

			// [Square]: Cycle Playback Speed (1.0x -> 1.25x -> 1.5x -> 2.0x -> 0.5x -> 0.75x -> 1.0x)
			if (pressed & platform::BUTTON_SQUARE) {
				const int next_spd = (speed_idx_ + 1) % 6;
				speed_idx_ = next_spd;
				if (player_) player_->set_speed(SPEED_VALUES[speed_idx_]);
				char buf[48];
				snprintf(buf, sizeof(buf), "Playback Speed: %s", SPEED_LABELS[speed_idx_]);
				toast_.show(buf);
				show_overlay();
			}

			if (volume_focused_) {
				if (pressed & platform::BUTTON_LEFT) step_volume(-0.05f);
				if (pressed & platform::BUTTON_RIGHT) step_volume(0.05f);
				if (pressed & platform::BUTTON_DOWN) {
					volume_focused_ = false;
					show_overlay();
				}
				if (pressed & (platform::BUTTON_UP | platform::BUTTON_OPTIONS)) {
					volume_focused_ = false;
					open_audio_subs_menu();
				}
			} else {
				// [D-Pad Left / Right or Left Stick]: Seek -10s / +10s with hold-to-scrub acceleration
				if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) {
					const double now_t = platform::now();
					if (now_t - last_seek_input_time_ < 0.28) seek_streak_++;
					else seek_streak_ = 1;
					last_seek_input_time_ = now_t;

					const double dstep = (seek_streak_ >= 16) ? 60.0
							: (seek_streak_ >= 10) ? 30.0
							: (seek_streak_ >= 5) ? 20.0
							: SEEK_STEP;
					if (pressed & platform::BUTTON_LEFT) queue_seek(-dstep);
					if (pressed & platform::BUTTON_RIGHT) queue_seek(dstep);
				}
				if (pressed & platform::BUTTON_UP) {
					volume_focused_ = true;
					show_overlay();
				} else if (pressed & platform::BUTTON_OPTIONS) {
					open_audio_subs_menu();
				}
				if (pressed & platform::BUTTON_DOWN) {
					if (args_.external && args_.stream.addon_name == "YouTube")
						related_panel_.focused = true;
					show_overlay();
				}
			}
		}
	}

	if (pending_seek_ >= 0) {
		seek_timer_ -= dt;
		if (seek_timer_ <= 0) {
			player_->seek(pending_seek_);
			if (session_) stremio().player_seeked((int64_t)(pending_seek_ * 1000), (int64_t)(player_->duration() * 1000));
			pending_seek_ = -1;
		}
	}
	// Report real playback time only: a seek still being chosen isn't "watched".
	if (session_ && state == VideoPlayer::PLAYING && pending_seek_ < 0) {
		report_timer_ -= dt;
		if (report_timer_ <= 0) {
			report_timer_ = REPORT_EVERY;
			stremio().player_time_changed((int64_t)(player_->position() * 1000), (int64_t)(player_->duration() * 1000));
		}
	}
	update_sponsor_skip(player_->position(), dt);

	// Overlay: visible while not playing or recently used; fades out otherwise.
	const bool keep = state != VideoPlayer::PLAYING || pending_seek_ >= 0 || menu_open_ || related_panel_.focused;
	if (!keep) overlay_timer_ -= dt;
	const float target = (keep || overlay_timer_ > 0) ? 1.0f : 0.0f;
	overlay_ += (target - overlay_) * std::min(1.0f, (float)dt * 12.0f);
	menu_ += ((menu_open_ ? 1.0f : 0.0f) - menu_) * std::min(1.0f, (float)dt * 12.0f);
	related_panel_.animate(dt);
	if (target == 0.0f && overlay_ < 0.015f) overlay_ = 0.0f;
	if (target == 1.0f && overlay_ > 0.985f) overlay_ = 1.0f;
	if (!menu_open_ && menu_ < 0.015f) menu_ = 0.0f;
	if (menu_open_ && menu_ > 0.985f) menu_ = 1.0f;
	for (Column &c : columns_) {
		c.scroll = ui::follow(c.scroll, c.selected * (ROW_H + ROW_GAP), ROW_H, LIST_BOTTOM - LIST_TOP, dt);
	}
	toast_.update(dt);
}

void PlayerScreen::draw_subtitles(Renderer &r, float vx, float vy, float vw, float vh) {
	VideoPlayer::Subtitle sub;
	std::string text;
	const double sub_time = player_->position() + (double)theme::subtitle_delay_seconds();
	if (sub_kind_ == SubtitleOption::EMBEDDED && player_->current_subtitle(sub)) {
		if (sub.image) {
			r.image_cover(*sub.image, vx + sub.x * vw, vy + sub.y * vh, sub.w * vw, sub.h * vh);
			return;
		}
		text = sub.text;
	} else if (sub_kind_ == SubtitleOption::ADDON && addon_cues_for_ == sub_id_) {
		if (const SubtitleCue *cue = cue_at(addon_cues_, sub_time)) text = cue->text;
	}
	if (text.empty()) return;
	Font &f = fonts_.subtitle;
	const Color text_col = theme::subtitle_color();
	const int style = theme::subtitle_style_index();
	const float bg_opacity = std::clamp(theme::subtitle_bg_opacity_pct() / 100.0f, 0.0f, 1.0f);
	const float v_offset_px = H * (std::clamp(theme::subtitle_vertical_offset_pct(), 0, 30) / 100.0f);
	const std::vector<std::string> lines = f.wrap(text, std::min(vw, W) * 0.82f);
	const float line_h = f.size() * 1.34f;
	// Position according to custom vertical offset, and above the controls while they show.
	const bool youtube_video = args_.external && args_.stream.addon_name == "YouTube";
	const float controls_shift = youtube_video
			? player_ui::related_controls_shift(theme::ui_scale(), related_panel_.slide) : 0.0f;
	const bool controls_visible = !menu_open_ && (overlay_ > 0.5f ||
			(controls_shift > 0.0f && overlay_ > 0.01f));
	const float bottom = player_ui::subtitle_bottom(vy + vh, H, theme::ui_scale(),
			v_offset_px, controls_visible, controls_shift);
	float baseline = bottom - (lines.size() - 1) * line_h;
	for (const std::string &line : lines) {
		const float w = f.measure(line);
		const float x = (W - w) / 2;
		if (style == 0) {
			if (bg_opacity > 0.01f) {
				r.rounded_rect(x - S(14), baseline - f.size() * 0.95f, w + S(28), line_h, S(8), rgb(0x000000, bg_opacity * 0.85f));
			}
			r.text(f, line, x, baseline, text_col);
		} else if (style == 1) {
			if (bg_opacity > 0.01f) {
				r.rounded_rect(x - S(14), baseline - f.size() * 0.95f, w + S(28), line_h, S(8), rgb(0x000000, std::max(0.35f, bg_opacity)));
			}
			r.text(f, line, x, baseline, text_col);
		} else if (style == 2) {
			const Color outline = rgb(0x000000, 0.95f);
			r.text(f, line, x - S(2), baseline, outline);
			r.text(f, line, x + S(2), baseline, outline);
			r.text(f, line, x, baseline - S(2), outline);
			r.text(f, line, x, baseline + S(2), outline);
			r.text(f, line, x + S(2), baseline + S(2), outline);
			r.text(f, line, x, baseline, text_col);
		} else {
			r.text(f, line, x + S(2), baseline + S(2), rgb(0x000000, 0.75f));
			r.text(f, line, x, baseline, text_col);
		}
		baseline += line_h;
	}
}

void PlayerScreen::draw_menu(Renderer &r) {
	r.push(W / 2, H / 2, 1.0f, menu_, 0.25f); // mask text snaps out before its black preblend ghosts over video
	ui::glass_panel(r, PANEL_X, S(12), PANEL_W - S(12), H - S(24), theme::RADIUS_BOX,
			theme::BASE_100, 0.97f, theme::BASE_300);
	r.text(fonts_.page_header, "Audio & subtitles", COL_SUB_X, S(96), theme::BASE_CONTENT);

	auto column = [&](int index, const char *title, float x, float w, const std::vector<std::pair<std::string, std::string>> &rows,
						  int active) {
		const bool focused = menu_column_ == index;
		r.text(fonts_.section, title, x, LIST_TOP - S(24), focused ? theme::BASE_CONTENT : theme::BASE_CONTENT_MUTED);
		const Column &col = columns_[index];
		const float R = theme::RADIUS_FIELD;
		for (int i = 0; i < (int)rows.size(); i++) {
			const float y = LIST_TOP + i * (ROW_H + ROW_GAP) - col.scroll;
			if (y + ROW_H < LIST_TOP - S(4) || y > LIST_BOTTOM) continue;
			const float sel = (focused && i == col.selected) ? 1.0f : 0.0f;
			ui::begin_focus(r, x, y, w, ROW_H, R, sel, 1.0f);
			r.rounded_rect(x, y, w, ROW_H, R, mix(theme::BASE_200, theme::PRIMARY, 0.3f * sel));
			if (i == active) ui::status(r, x + S(26), y + ROW_H / 2); // the track in use
			const float tx = x + S(46), tw = w - (tx - x) - S(16);
			const bool two_lines = !rows[i].second.empty();
			const float label_y = two_lines ? y + S(31) : y + ROW_H / 2 + S(9);
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(rows[i].first, tw), tx, label_y, theme::BASE_CONTENT);
			if (two_lines) {
				r.text(fonts_.small, fonts_.small.ellipsize(rows[i].second, tw), tx, y + S(56), theme::BASE_CONTENT_MUTED);
			}
			r.pop();
		}
		if (rows.empty()) r.text(fonts_.body, "None in this video", x, LIST_TOP + S(30), theme::BASE_CONTENT_MUTED);
	};

	std::vector<std::pair<std::string, std::string>> subs, audio;
	int active_sub = 0, active_audio = -1;
	for (int i = 0; i < (int)sub_options_.size(); i++) {
		const SubtitleOption &o = sub_options_[i];
		subs.push_back({ o.label, o.detail });
		if (o.kind == sub_kind_ && (o.kind == SubtitleOption::OFF || o.id == sub_id_)) active_sub = i;
	}
	for (int i = 0; i < (int)audio_tracks_.size(); i++) {
		// "Spanish · Doblaje · 5.1 AC3": codec and channels on the second line.
		const std::string &label = audio_tracks_[i].label;
		const size_t dot = label.rfind(" \xC2\xB7 ");
		if (dot == std::string::npos) {
			audio.push_back({ label, "" });
		} else {
			audio.push_back({ label.substr(0, dot), label.substr(dot + 4) });
		}
		if (audio_tracks_[i].id == player_->audio_track()) active_audio = i;
	}
	column(0, "Subtitles", COL_SUB_X, COL_SUB_W, subs, active_sub);
	column(1, "Audio", COL_AUDIO_X, COL_AUDIO_W, audio, active_audio);

	// Live Subtitle & Playback Speed quick-bar at the bottom of the panel
	const float qy = H - S(138);
	const float qw = W - S(48) - COL_SUB_X;
	ui::glass_panel(r, COL_SUB_X, qy, qw, S(56), theme::RADIUS_SELECTOR,
			theme::BASE_200, 0.94f, theme::BASE_300);
	char qbuf[160];
	snprintf(qbuf, sizeof(qbuf),
			"Delay [L1/R1]: %+.1fs   \xC2\xB7   Speed [L2/R2]: %s   \xC2\xB7   Pos [\xE2\x96\xB3]: %d%%   \xC2\xB7   Size [\xE2\x96\xA1]: %dpx",
			theme::subtitle_delay_seconds(), SPEED_LABELS[speed_idx_],
			theme::subtitle_vertical_offset_pct(), theme::subtitle_pixel_size());
	r.text(fonts_.small, fonts_.small.ellipsize(qbuf, qw - S(32)), COL_SUB_X + S(16), qy + S(34), theme::ACCENT);

	ui::hints(r, fonts_.small,
			{ { "\xC3\x97", "Select" },
			  { "\xE2\x97\x80 \xE2\x96\xB6", "Column" },
			  { "L1/R1", "Sub Delay" },
			  { "L2/R2", "Speed" },
			  { "\xE2\x97\x8B", "Close" } },
			COL_SUB_X, H - S(48));
	r.pop();
}

void PlayerScreen::draw_related(Renderer &r) {
	if (!args_.external || args_.stream.addon_name != "YouTube" || related_panel_.slide <= 0) return;
	const player_ui::RelatedLayout layout = player_ui::related_layout(
			W, H, theme::ui_scale(), related_panel_.slide,
			static_cast<int>(related_videos_.size()), related_panel_.selected);
	r.text(fonts_.body, "Related videos", layout.left, layout.top, theme::BASE_CONTENT);
	if (related_videos_.empty()) {
		r.text(fonts_.small, related_status_.empty() ? "No related videos" : related_status_,
				layout.left, layout.top + S(34), theme::BASE_CONTENT_MUTED);
		return;
	}
	const float width = layout.width, height = layout.height;
	for (int i = layout.first; i < static_cast<int>(related_videos_.size()) && i < layout.first + layout.shown; ++i) {
		const youtube::Video &video = related_videos_[static_cast<size_t>(i)];
		const float x = layout.left + (i - layout.first) * (width + layout.gap), y = layout.top + S(16);
		const bool focused = related_panel_.focused && i == related_panel_.selected;
		r.rounded_rect(x - S(3), y - S(3), width + S(6), height + S(6), S(8),
				focused ? theme::PRIMARY : theme::BASE_200);
		r.rounded_rect(x, y, width, height, S(6), theme::BASE_200);
		if (!video.thumbnail.empty()) {
			const Texture art = images::get(video.thumbnail);
			if (art.valid()) r.image_cover(art, x, y, width, height);
		}
		r.vertical_fade(x, y + height * 0.4f, width, height * 0.6f, rgb(0x000000), 0.0f, 0.95f);
		r.text(fonts_.small, fonts_.small.ellipsize(video.title, width - S(16)),
				x + S(8), y + height - S(12), theme::BASE_CONTENT);
	}
}

void PlayerScreen::draw(Renderer &r) {
	// Video, letterboxed to keep its aspect ratio relative to the active display preset.
	const Texture &frame = player_->frame();
	float vx = 0, vy = 0, vw = W, vh = H;
	if (frame.valid()) {
		const float video_aspect = (float)frame.picture_width() / frame.height;
		const float disp_aspect = theme::display_aspect_ratio();
		if (video_aspect >= disp_aspect) {
			vw = W;
			vh = H * (disp_aspect / video_aspect);
		} else {
			vh = H;
			vw = W * (video_aspect / disp_aspect);
		}
		vx = (W - vw) / 2;
		vy = (H - vh) / 2;
		r.image(frame, vx, vy, vw, vh);
	}

	// Status in the middle.
	const VideoPlayer::State state = player_->state();
	std::string status;
	bool error = false;
	switch (state) {
		case VideoPlayer::OPENING: status = "Loading\xE2\x80\xA6"; break;
		case VideoPlayer::BUFFERING: status = "Buffering\xE2\x80\xA6"; break;
		case VideoPlayer::PAUSED: status = "Paused"; break;
		case VideoPlayer::FAILED:
			status = player_->error() + "  \xC2\xB7  Press \xE2\x97\x8B to choose another stream";
			error = true;
			break;
		default: break;
	}

	if (frame.valid()) draw_subtitles(r, vx, vy, vw, vh);

	if (!status.empty() && menu_ < 0.5f && !still_watching_open_) {
		Font &f = fonts_.card_title;
		const std::string shown = f.ellipsize(status, W - 240);
		r.text(f, shown, (W - f.measure(shown)) / 2, H / 2, error ? theme::ERROR : theme::BASE_CONTENT);
		// Torrents: peers and speed under "Loading…" / "Buffering…".
		const std::string detail = state == VideoPlayer::OPENING || state == VideoPlayer::BUFFERING ? player_->source_status() : "";
		if (!detail.empty()) {
			Font &b = fonts_.body;
			const std::string line = b.ellipsize(detail, W - 240);
			r.text(b, line, (W - b.measure(line)) / 2, H / 2 + S(48), theme::BASE_CONTENT_MUTED);
		}
	}

	// Bottom overlay: title, volume slider, progress, times, hints (+ top-right clock when enabled).
	if (overlay_ > 0.01f && state != VideoPlayer::FAILED && menu_ < 0.99f &&
			!still_watching_open_ && !autoplay_active_) {
		r.push(W / 2, H / 2, 1.0f, overlay_ * (1.0f - menu_), 0.25f);
		const bool youtube_video = args_.external && args_.stream.addon_name == "YouTube";
		const float controls_shift = youtube_video
				? player_ui::related_controls_shift(theme::ui_scale(), related_panel_.slide) : 0.0f;
		const float fade_height = S(330) + controls_shift;
		r.vertical_fade(0, H - fade_height, W, fade_height, rgb(0x000000), 0.0f, 0.85f);
		if (youtube_video) draw_related(r);
		const float x = 120, right = W - 120;
		const float y = H - S(150) - controls_shift;

		if (theme::clock_enabled()) {
			const std::string clk = theme::format_clock_time();
			const float cw = fonts_.card_title.measure(clk);
			const float cpad = S(18);
			const float cpw = cw + cpad * 2.0f;
			const float cph = S(44);
			const float cpx = right - cpw;
			const float cpy = S(42);
			ui::glass_panel(r, cpx, cpy, cpw, cph, cph * 0.5f, theme::BASE_200, 0.90f, theme::PRIMARY);
			r.text(fonts_.card_title, clk, cpx + cpad, cpy + cph * 0.5f + S(8), theme::BASE_CONTENT);
		}

		// Interactive volume slider + Playback Speed badge in bottom overlay
		const float vol_w = S(270), vol_h = S(46);
		const float vol_x = right - vol_w, vol_y = y - S(32);
		draw_volume_slider(r, vol_x, vol_y, vol_w, vol_h, volume_focused_);

		const std::string spd_lbl = std::string("Speed: ") + SPEED_LABELS[speed_idx_];
		const float spd_bw = ui::badge_width(fonts_.small, spd_lbl);
		const float spd_bx = vol_x - spd_bw - S(16);
		ui::badge(r, fonts_.small, spd_lbl, spd_bx, vol_y + S(8),
				speed_idx_ != 2 ? theme::ACCENT : theme::BASE_300,
				speed_idx_ != 2 ? theme::ACCENT_CONTENT : theme::BASE_CONTENT);

		const float max_title_w = std::max(S(120), spd_bx - x - S(24));
		r.text(fonts_.page_header, fonts_.page_header.ellipsize(args_.title, max_title_w), x, y, theme::BASE_CONTENT);
		if (!args_.subtitle.empty()) {
			r.text(fonts_.body, fonts_.body.ellipsize(args_.subtitle, max_title_w), x, y + S(36), theme::BASE_CONTENT_MUTED);
		}
		const double duration = player_->duration();
		const double position = pending_seek_ >= 0 ? pending_seek_ : player_->position();
		const float bar_y = H - S(72) - controls_shift;

		if (!volume_focused_) {
			r.rounded_rect(x - S(2), bar_y - S(2), right - x + S(4), S(12), S(6), theme::PRIMARY.with_alpha(0.35f));
		}
		ui::progress(r, x, bar_y, right - x, S(8), duration > 0 ? (float)(position / duration) : 1.0f);
		const float ty = bar_y + S(42);
		r.text(fonts_.body, format_time(position), x, ty, theme::BASE_CONTENT);
		const std::string total = format_time(duration);
		r.text(fonts_.body, total, right - fonts_.body.measure(total), ty, theme::BASE_CONTENT);

		std::vector<ui::Hint> hints;
		hints.push_back({ "\xC3\x97", is_intro_active()
				? (intro_is_recap_ ? "Skip Recap" : "Skip Intro")
				: "Play / Pause" });
		if (related_panel_.focused) {
			hints.clear();
			hints.push_back({ "\xE2\x97\x80 \xE2\x96\xB6", "Choose video" });
			hints.push_back({ "\xC3\x97", "Play" });
			hints.push_back({ "\xE2\x96\xB2 / \xE2\x97\x8B", "Controls" });
		} else if (volume_focused_) {
			hints.push_back({ "\xE2\x97\x80 \xE2\x96\xB6", "Volume" });
			hints.push_back({ "\xE2\x96\xB3", "Mute" });
			hints.push_back({ "\xE2\x96\xBC", "Seek Mode" });
		} else {
			hints.push_back({ "\xE2\x97\x80 \xE2\x96\xB6", "-10s / +10s" });
			hints.push_back({ "L2 / R2", "Rew / FF 30s" });
			if (args_.external && args_.youtube_playlist_index > 0) {
				hints.push_back({ "L1", "Prev video" });
			} else if (is_series_episode() && prev_episode_ && position < 12.0) {
				hints.push_back({ "L1", "Prev Ep" });
			} else {
				hints.push_back({ "L1", "Restart" });
			}
			const int next = args_.youtube_playlist_index + 1;
			if (args_.external && args_.youtube_playlist_index >= 0 &&
					next < static_cast<int>(args_.youtube_playlist.size())) {
				hints.push_back({ "R1", "Next video" });
			} else {
				hints.push_back({ "R1", "+60s" });
			}
			hints.push_back({ "\xE2\x96\xB3", (saved_resume_pos_ > 5.0 && position < 15.0) ? "Resume Pos" : "Restart" });
			hints.push_back({ "\xE2\x96\xA1", "Speed" });
			if (youtube_video) hints.push_back({ "\xE2\x96\xBC", "Related" });
		}
		if (!related_panel_.focused) {
			hints.push_back({ "OPTIONS", "Subs & Audio" });
			hints.push_back({ "\xE2\x97\x8B", "Back" });
		}
		ui::hints(r, fonts_.small, hints, (W - ui::hints_width(fonts_.small, hints)) / 2, ty);
		r.pop();
	}

	if (is_intro_active()) draw_skip_intro(r);

	if (menu_ > 0.01f && !still_watching_open_) draw_menu(r);

	if (autoplay_active_ && !still_watching_open_) draw_autoplay(r);

	if (still_watching_open_) draw_still_watching(r);

	toast_.draw(r, fonts_.body, W / 2, S(40));
}
