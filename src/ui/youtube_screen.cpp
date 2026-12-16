#include "youtube_screen.h"

#include "../platform/platform.h"
#include "../core/stremio.h"
#include "card.h"
#include "components.h"
#include "login_screen.h"
#include "layout.h"
#include "player_screen.h"
#include "theme.h"
#include "youtube_shortcuts.h"

#include <algorithm>
#include <cmath>

namespace {

using theme::S;
const float W = 1920;
const float MARGIN_X = 120;
const int KEY_COLS = 6;

int result_columns() {
	return std::clamp((int)std::round(5.0f * theme::DEFAULT_UI_SCALE / theme::ui_scale()), 4, 6);
}

float result_cards_top(float header_hidden) {
	return S(270) - S(252) * header_hidden;
}

float result_card_height() {
	const int cols = result_columns();
	const float width = (W - 2 * MARGIN_X - S(24) * (cols - 1)) / cols;
	return width * 9.0f / 16.0f;
}
} // namespace

YouTubeScreen::YouTubeScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {
	build_keys();
	status_ = "Search videos, playlists, or enter a public playlist ID";
}

void YouTubeScreen::build_keys() {
	const std::string chars = "abcdefghijklmnopqrstuvwxyz0123456789";
	for (int i = 0; i < static_cast<int>(chars.size()); i++) {
		const std::string c(1, chars[static_cast<size_t>(i)]);
		keys_.push_back({c, c, i % KEY_COLS, i / KEY_COLS, 1});
	}
	const int row = (static_cast<int>(chars.size()) + KEY_COLS - 1) / KEY_COLS;
	keys_.push_back({"-", "-", 0, row, 1});
	keys_.push_back({"_", "_", 1, row, 1});
	keys_.push_back({"ABC", "", 2, row, 2});
	keys_.push_back({"Mode", "", 4, row, 2});
	keys_.push_back({"Space", " ", 0, row + 1, 2});
	keys_.push_back({"Del", "", 2, row + 1, 1});
	keys_.push_back({"Clear", "", 3, row + 1, 1});
	keys_.push_back({"Search", "", 4, row + 1, 2});
}

int YouTubeScreen::key_at(int col, int row) const {
	for (int i = 0; i < static_cast<int>(keys_.size()); i++) {
		const Key &key = keys_[static_cast<size_t>(i)];
		if (key.row == row && col >= key.col && col < key.col + key.span) return i;
	}
	return -1;
}

void YouTubeScreen::invalidate_requests() {
	++request_generation_;
	loading_ = false;
	resolving_ = false;
	video_paging_.loading = false;
	playlist_paging_.loading = false;
}

void YouTubeScreen::press_key(const Key &key) {
	if (key.label == "ABC") {
		uppercase_ = !uppercase_;
		return;
	}
	if (key.label == "Mode") {
		mode_ = youtube_ui::next_search_mode(mode_);
		invalidate_requests();
		videos_.clear();
		playlists_.clear();
		search_cards_.clear();
		saved_search_videos_.clear();
		video_paging_ = youtube::SearchPagination{};
		playlist_paging_ = youtube::SearchPagination{};
		card_focus_.clear();
		playlist_open_ = false;
		selected_ = 0;
		result_scroll_ = 0;
		status_ = mode_ == SearchMode::PLAYLIST_ID ? "Enter a public playlist ID or URL" : "Press Search to continue";
		if (!query_.empty() && query_.size() <= 100 && mode_ != SearchMode::PLAYLIST_ID) begin_search();
		return;
	}
	if (key.label == "Search") {
		begin_search();
		if (loading_) area_ = RESULTS;
		return;
	}
	if (key.label == "Clear") {
		query_.clear();
		videos_.clear();
		playlists_.clear();
		search_cards_.clear();
		saved_search_videos_.clear();
		video_paging_ = youtube::SearchPagination{};
		playlist_paging_ = youtube::SearchPagination{};
		playlist_open_ = false;
		card_focus_.clear();
		selected_ = 0;
		result_scroll_ = 0;
		status_ = "Search videos, playlists, or enter a public playlist ID";
		invalidate_requests();
		return;
	}
	if (key.label == "Del") {
		if (!query_.empty()) query_.pop_back();
	} else if (query_.size() < 100) {
		std::string text = key.text;
		if (uppercase_ && text.size() == 1 && text[0] >= 'a' && text[0] <= 'z') text[0] -= 'a' - 'A';
		query_ += text;
	}
	invalidate_requests();
	videos_.clear();
	playlists_.clear();
	search_cards_.clear();
	saved_search_videos_.clear();
	video_paging_ = youtube::SearchPagination{};
	playlist_paging_ = youtube::SearchPagination{};
	playlist_open_ = false;
	card_focus_.clear();
	selected_ = 0;
	result_scroll_ = 0;
	status_ = query_.empty() ? "Enter a query or playlist ID" : "Press Search to continue";
	cursor_time_ = 0;
}

void YouTubeScreen::begin_search() {
	if (query_.empty()) {
		status_ = "Enter a search term";
		return;
	}
	if (mode_ == SearchMode::PLAYLIST_ID) {
		playlists_.clear();
		const std::string id = youtube::playlist_id_from_input(query_);
		if (id.empty()) {
			status_ = "Invalid YouTube playlist ID or URL";
			return;
		}
		begin_playlist(id, "Public playlist");
		return;
	}
	invalidate_requests();
	videos_.clear();
	playlists_.clear();
	playlist_open_ = false;
	card_focus_.clear();
	search_cards_.clear();
	saved_search_videos_.clear();
	video_paging_ = youtube::SearchPagination{};
	playlist_paging_ = youtube::SearchPagination{};
	selected_ = 0;
	result_scroll_ = 0;
	status_ = "Searching YouTube\u2026";
	if (query_.size() > 100) {
		status_ = "Enter a search term (100 characters maximum)";
		return;
	}
	if (youtube_ui::searches_videos(mode_)) load_search_page(false, true);
	if (youtube_ui::searches_playlists(mode_)) load_search_page(true, true);
}

void YouTubeScreen::update_search_status() {
	loading_ = video_paging_.loading || playlist_paging_.loading;
	status_.clear();
	if (youtube_ui::searches_videos(mode_)) status_ = std::to_string(videos_.size()) + " videos";
	if (youtube_ui::searches_playlists(mode_)) {
		if (!status_.empty()) status_ += " \xC2\xB7 ";
		status_ += std::to_string(playlists_.size()) + " playlists";
	}
	if (loading_) status_ += " \xC2\xB7 loading\u2026";
	else if (!video_paging_.error.empty() || !playlist_paging_.error.empty())
		status_ += " \xC2\xB7 " + (!video_paging_.error.empty() ? video_paging_.error : playlist_paging_.error);
	else if (video_paging_.truncated || playlist_paging_.truncated) status_ += " \xC2\xB7 search limit reached";
	else if (!video_paging_.continuation.empty() || !playlist_paging_.continuation.empty())
		status_ += " \xC2\xB7 scroll down for more";
}

void YouTubeScreen::finish_search_page(bool playlists, const std::string &requested,
		const std::string &continuation, const std::string &error, bool truncated) {
	youtube::SearchPagination &paging = playlists ? playlist_paging_ : video_paging_;
	paging.complete(requested, continuation, error, truncated, playlists ? playlists_.size() : videos_.size());
	update_search_status();
}

void YouTubeScreen::load_search_page(bool playlists, bool first) {
	youtube::SearchPagination &paging = playlists ? playlist_paging_ : video_paging_;
	if (paging.loading || (!first && paging.continuation.empty())) return;
	const std::string token = first ? "" : paging.continuation;
	const uint64_t generation = request_generation_;
	const std::weak_ptr<int> alive = alive_;
	paging.loading = true;
	paging.error.clear();
	update_search_status();
	if (playlists) {
		auto callback = [this, alive, generation, token, first](youtube::PlaylistSearchResult result) {
			if (alive.expired() || generation != request_generation_) return;
			std::vector<SearchCard> added;
			for (auto &item : result.playlists) {
				if (playlist_paging_.ids.count(item.id)) continue;
				if (playlists_.size() >= youtube::MAX_SEARCH_RESULTS) { result.truncated = true; break; }
				playlist_paging_.ids.insert(item.id);
				added.push_back({true, playlists_.size()});
				playlists_.push_back(std::move(item));
			}
			if (first && !search_cards_.empty()) {
				search_cards_.insert(search_cards_.begin(), added.begin(), added.end());
				card_focus_.insert(card_focus_.begin(), added.size(), 0.0f);
				if (area_ == RESULTS) selected_ += static_cast<int>(added.size());
			} else {
				search_cards_.insert(search_cards_.end(), added.begin(), added.end());
				card_focus_.insert(card_focus_.end(), added.size(), 0.0f);
			}
			finish_search_page(true, token, result.continuation, result.error, result.truncated);
		};
		if (first) youtube::search_playlists_async(query_, callback);
		else youtube::search_more_playlists_async(token, callback);
	} else {
		auto callback = [this, alive, generation, token](youtube::SearchResult result) {
			if (alive.expired() || generation != request_generation_) return;
			for (auto &item : result.videos) {
				if (video_paging_.ids.count(item.id)) continue;
				if (videos_.size() >= youtube::MAX_SEARCH_RESULTS) { result.truncated = true; break; }
				video_paging_.ids.insert(item.id);
				search_cards_.push_back({false, videos_.size()});
				videos_.push_back(std::move(item));
				card_focus_.push_back(0.0f);
			}
			finish_search_page(false, token, result.continuation, result.error, result.truncated);
		};
		if (first) youtube::search_videos_async(query_, mode_ == SearchMode::POPULAR, callback);
		else youtube::search_more_async(token, callback);
	}
}

void YouTubeScreen::begin_playlist(const std::string &id, const std::string &title) {
	invalidate_requests();
	const uint64_t generation = request_generation_;
	const std::weak_ptr<int> alive = alive_;
	playlist_open_ = true;
	playlist_title_ = title;
	saved_search_selection_ = selected_;
	saved_search_videos_ = std::move(videos_);
	videos_.clear();
	card_focus_.clear();
	selected_ = 0;
	result_scroll_ = 0;
	loading_ = true;
	status_ = "Loading playlist\u2026";
	youtube::load_playlist_async(id, [this, alive, generation](youtube::SearchResult result) {
		if (alive.expired() || generation != request_generation_) return;
		loading_ = false;
		videos_ = std::move(result.videos);
		card_focus_.assign(videos_.size(), 0.0f);
		status_ = result.error.empty() ? std::to_string(videos_.size()) +
				(result.truncated ? " entries (playlist truncated)" : " entries") : result.error;
	}, [this, alive, generation]() {
		return !alive.expired() && generation == request_generation_;
	}, [this, alive, generation](size_t count) {
		if (alive.expired() || generation != request_generation_) return;
		status_ = "Loading playlist... " + std::to_string(count) + " entries";
	});
}

void YouTubeScreen::begin_playback() {
	if (!playlist_open_ && selected_ >= 0 && selected_ < static_cast<int>(search_cards_.size()) &&
			search_cards_[static_cast<size_t>(selected_)].playlist) {
		const size_t index = search_cards_[static_cast<size_t>(selected_)].index;
		if (index < playlists_.size()) {
			const youtube::Playlist playlist = playlists_[index];
			begin_playlist(playlist.id, playlist.title);
		}
		return;
	}
	const int video_index = playlist_open_ ? selected_ :
			(selected_ >= 0 && selected_ < static_cast<int>(search_cards_.size())
			 ? static_cast<int>(search_cards_[static_cast<size_t>(selected_)].index) : -1);
	if (video_index < 0 || video_index >= static_cast<int>(videos_.size()) || resolving_) return;
	invalidate_requests();
	const uint64_t generation = request_generation_;
	const youtube::Video video = videos_[static_cast<size_t>(video_index)];
	const int playlist_index = playlist_open_ ? selected_ : -1;
	const std::weak_ptr<int> alive = alive_;
	resolving_ = true;
	status_ = "Checking supported playback\u2026";
	platform::log("youtube: resolving selected video %s", video.id.c_str());
	youtube::resolve_async(video.id, [this, alive, generation, video, playlist_index](youtube::ResolvedStream stream) {
		if (alive.expired() || generation != request_generation_) return;
		resolving_ = false;
		if (!stream.error.empty() || stream.url.empty()) {
			status_ = stream.error.empty() ? "No supported stream is available" : stream.error;
			platform::log("youtube: playback resolution failed: %s", status_.c_str());
			return;
		}
		platform::log("youtube: direct stream resolved; opening native player");
		PlayerScreen::Args args;
		args.type = "movie";
		args.video_id = video.id;
		args.title = stream.title.empty() ? video.title : stream.title;
		args.subtitle = video.channel;
		args.external = true;
		if (playlist_index >= 0) {
			args.youtube_playlist = videos_;
			args.youtube_playlist_index = playlist_index;
		}
		args.stream.source = StreamItem::URL;
		args.stream.url = stream.url;
		args.external_audio_url = stream.audio_url;
		args.stream.name = "YouTube";
		args.stream.description = args.title;
		args.stream.addon_name = "YouTube";
		args.stream.request_headers = {
				"User-Agent: " + stream.user_agent,
				"Referer: https://www.youtube.com/"};
		nav_.push(std::unique_ptr<Screen>(new PlayerScreen(fonts_, nav_, args)));
	});
	if (!playlist_open_) {
		if (youtube_ui::searches_videos(mode_) && video_paging_.pages == 0) load_search_page(false, true);
		if (youtube_ui::searches_playlists(mode_) && playlist_paging_.pages == 0) load_search_page(true, true);
	}
}

void YouTubeScreen::move_keyboard(int dx, int dy) {
	const Key &key = keys_[static_cast<size_t>(key_)];
	if (dx != 0) {
		const int col = dx > 0 ? key.col + key.span : key.col - 1;
		if (col >= KEY_COLS) {
			if (!card_focus_.empty()) area_ = RESULTS;
			return;
		}
		const int next = key_at(col, key.row);
		if (next >= 0) key_ = next;
		return;
	}
	const int rows = keys_.back().row + 1;
	const int row = key.row + dy;
	if (row >= rows) {
		area_ = BAR;
		return;
	}
	if (row < 0) return;
	const int next = key_at(key.col, row);
	if (next >= 0) key_ = next;
}

void YouTubeScreen::move_results(int dx, int dy) {
	const youtube_ui::GridMove move = youtube_ui::move_result_grid(
			selected_, static_cast<int>(card_focus_.size()), result_columns(), dx, dy);
	selected_ = move.selected;
	if (move.exit == youtube_ui::GridExit::KEYBOARD) {
		area_ = KEYBOARD;
		return;
	}
	if (move.exit == youtube_ui::GridExit::BOTTOM &&
			(playlist_open_ || (!loading_ && video_paging_.continuation.empty() &&
			playlist_paging_.continuation.empty() &&
			(!youtube_ui::searches_videos(mode_) || video_paging_.pages > 0) &&
			(!youtube_ui::searches_playlists(mode_) || playlist_paging_.pages > 0)))) area_ = BAR;
}

void YouTubeScreen::update(double dt, uint32_t pressed) {
	cursor_time_ += dt;
	if ((pressed & platform::BUTTON_BACK) && area_ == RESULTS && playlist_open_ && !resolving_) {
		invalidate_requests();
		playlist_open_ = false;
		videos_ = std::move(saved_search_videos_);
		card_focus_.assign(search_cards_.size(), 0.0f);
		selected_ = card_focus_.empty() ? 0 : std::min(saved_search_selection_, static_cast<int>(card_focus_.size()) - 1);
		result_scroll_ = 0;
		if (mode_ == SearchMode::PLAYLIST_ID) {
			status_ = "Enter a public playlist ID";
			area_ = KEYBOARD;
		} else {
			update_search_status();
			if (youtube_ui::searches_videos(mode_) && video_paging_.pages == 0) load_search_page(false, true);
			if (youtube_ui::searches_playlists(mode_) && playlist_paging_.pages == 0) load_search_page(true, true);
		}
		return;
	}
	if (!stremio().logged_in() && (pressed & platform::BUTTON_BACK) && resolving_) {
		invalidate_requests();
		status_ = "Playback check cancelled";
		return;
	}
	if ((pressed & platform::BUTTON_BACK) && area_ == RESULTS && !resolving_) {
		area_ = KEYBOARD;
		return;
	}
	// Circle clears the keyboard; from the dock it retains sign-in navigation.
	if (!stremio().logged_in() && (pressed & platform::BUTTON_BACK) && area_ != KEYBOARD) {
		nav_.replace_root(std::unique_ptr<Screen>(new LoginScreen(fonts_, nav_)));
		return;
	}
	if (bar_.handle_shoulders(pressed, fonts_, nav_)) return;
	if (area_ == BAR) {
		if (bar_.handle_focused(pressed, fonts_, nav_)) return;
		if (pressed & platform::BUTTON_UP) area_ = card_focus_.empty() ? KEYBOARD : RESULTS;
	} else if (pressed & platform::BUTTON_OPTIONS) {
		area_ = BAR;
	} else if (area_ == KEYBOARD) {
		if (pressed & platform::BUTTON_L2) {
			std::string entered;
			const auto result = platform::text_input("YouTube search or playlist URL", query_, 2048, entered);
			if (result == platform::TextInputResult::ACCEPTED) {
				invalidate_requests();
				query_ = std::move(entered);
				videos_.clear();
				playlists_.clear();
				search_cards_.clear();
				saved_search_videos_.clear();
				video_paging_ = youtube::SearchPagination{};
				playlist_paging_ = youtube::SearchPagination{};
				card_focus_.clear();
				playlist_open_ = false;
				selected_ = 0;
				result_scroll_ = 0;
				status_ = "Press Search to continue";
			} else if (result != platform::TextInputResult::CANCELLED) {
				status_ = "System keyboard unavailable; use the on-screen keyboard";
			}
			return;
		}
		if (pressed & platform::BUTTON_LEFT) move_keyboard(-1, 0);
		if (pressed & platform::BUTTON_RIGHT) move_keyboard(1, 0);
		if (pressed & platform::BUTTON_UP) move_keyboard(0, -1);
		if (pressed & platform::BUTTON_DOWN) move_keyboard(0, 1);
		if (pressed & platform::BUTTON_ACCEPT) {
			press_key(keys_[static_cast<size_t>(key_)]);
		} else {
			switch (youtube_ui::keyboard_shortcut(pressed)) {
				case youtube_ui::KeyboardShortcut::SPACE:
					if (query_.size() < 100) press_key(Key{"Space", " ", 0, 0, 2});
					break;
				case youtube_ui::KeyboardShortcut::BACKSPACE:
					press_key(Key{"Del", "", 0, 0, 1});
					break;
				case youtube_ui::KeyboardShortcut::CLEAR:
					press_key(Key{"Clear", "", 0, 0, 2});
					break;
				case youtube_ui::KeyboardShortcut::NONE:
					break;
			}
		}
	} else {
		if (pressed & platform::BUTTON_LEFT) move_results(-1, 0);
		if (pressed & platform::BUTTON_RIGHT) move_results(1, 0);
		if (pressed & platform::BUTTON_UP) move_results(0, -1);
		if (pressed & platform::BUTTON_DOWN) move_results(0, 1);
		if (!playlist_open_ && (pressed & (platform::BUTTON_DOWN | platform::BUTTON_RIGHT)) &&
				!search_cards_.empty() && selected_ + 2 * result_columns() >= static_cast<int>(search_cards_.size())) {
			if (youtube_ui::searches_videos(mode_)) load_search_page(false, video_paging_.pages == 0);
			if (youtube_ui::searches_playlists(mode_)) load_search_page(true, playlist_paging_.pages == 0);
		}
		if ((pressed & platform::BUTTON_ACCEPT) && !resolving_) begin_playback();
		if ((pressed & platform::BUTTON_BACK) && resolving_) {
			invalidate_requests();
			status_ = "Playback check cancelled";
		}
	}
	for (size_t i = 0; i < keys_.size(); i++) {
		keys_[i].focus = ui::approach(keys_[i].focus,
				(area_ == KEYBOARD && static_cast<int>(i) == key_) ? 1.0f : 0.0f, dt);
	}
	for (size_t i = 0; i < card_focus_.size(); i++) {
		card_focus_[i] = ui::approach(card_focus_[i],
				(area_ == RESULTS && static_cast<int>(i) == selected_) ? 1.0f : 0.0f, dt);
	}
	bar_.update(dt, area_ == BAR, area_ != RESULTS || selected_ < result_columns());
	const bool browsing_lower_rows = (area_ == RESULTS || area_ == BAR) &&
			!card_focus_.empty() && selected_ >= result_columns();
	header_hidden_ = ui::approach(header_hidden_, browsing_lower_rows ? 1.0f : 0.0f, dt);
	if ((area_ == RESULTS || area_ == BAR) && !card_focus_.empty()) {
		const float top = result_cards_top(header_hidden_);
		const float card_h = result_card_height();
		const float focus_top = S(102);
		const float target = ui::layout::grid_scroll_target(result_scroll_, top,
				selected_ / result_columns(), card_h + S(20), card_h,
				focus_top, bar_.content_bottom(), S(24));
		result_scroll_ = std::max(std::min(0.0f, top - focus_top),
				ui::approach(result_scroll_, target, dt));
	} else {
		result_scroll_ = 0;
	}
}

void YouTubeScreen::draw(Renderer &r) {
	const float top_y = S(150);
	const float key_s = S(56), key_gap = S(7);
	const float query_h = S(72);
	const float kb_w = KEY_COLS * key_s + (KEY_COLS - 1) * key_gap;
	const float keys_top = top_y + query_h + S(24);
	const bool expanded = area_ == RESULTS || (area_ == BAR && !card_focus_.empty());
	const int cols = expanded ? result_columns() : 3;
	const float results_x = expanded ? MARGIN_X : MARGIN_X + kb_w + S(64);
	const float view_w = W - MARGIN_X - results_x;
	const float card_gap = S(24);
	const float card_w = (view_w - card_gap * (cols - 1)) / cols;
	const float card_h = card_w * 9.0f / 16.0f;
	const float cards_top = result_cards_top(header_hidden_);
	const float row_step = card_h + S(20);
	const float bottom = bar_.content_bottom();
	const float clip_top = ui::layout::scrolling_content_top(S(102), S(10), 1.0f - header_hidden_);

	const float header_opacity = 1.0f - header_hidden_;
	const float header_offset = S(150) * header_hidden_;
	if (header_opacity > 0.001f) {
		r.push(0, 0, 1.0f, header_opacity);
		r.text(fonts_.page_header, "YouTube", MARGIN_X, S(96) - header_offset, theme::BASE_CONTENT);
		r.text(fonts_.body, "Anonymous search \xC2\xB7 supported on-demand playback only",
				MARGIN_X + S(230), S(93) - header_offset, theme::BASE_CONTENT_MUTED);
		r.pop();
	}

	if (!expanded) {
	const float keyboard_panel_bottom = keys_top + (keys_.back().row + 1) * (key_s + key_gap) + S(12);
	ui::glass_panel(r, MARGIN_X - S(18), S(130), kb_w + S(36),
			keyboard_panel_bottom - S(130), theme::RADIUS_BOX, theme::BASE_200, 0.88f, theme::BASE_300);

	const float focus = area_ == KEYBOARD ? 1.0f : 0.0f;
	ui::begin_focus(r, MARGIN_X, top_y, kb_w, query_h, theme::RADIUS_FIELD, focus, 1.0f);
	ui::glass_panel(r, MARGIN_X, top_y, kb_w, query_h, theme::RADIUS_FIELD, theme::BASE_300, 0.85f, theme::BASE_300);
	const std::string shown = query_.size() > 25 ? "\xE2\x80\xA6" + query_.substr(query_.size() - 24) : query_;
	r.text(fonts_.card_title, shown.empty() ? "Type a search" : fonts_.card_title.ellipsize(shown, kb_w - S(34)),
			MARGIN_X + S(16), top_y + query_h / 2 + S(8),
			shown.empty() ? theme::BASE_CONTENT_MUTED : theme::BASE_CONTENT);
	if (!shown.empty() && std::fmod(cursor_time_, 1.0) < 0.55) {
		r.rect(MARGIN_X + S(18) + fonts_.card_title.measure(shown), top_y + S(13), S(2), query_h - S(26), theme::PRIMARY);
	}
	ui::end_focus(r, MARGIN_X, top_y, kb_w, query_h, theme::RADIUS_FIELD, focus);

	for (const Key &key : keys_) {
		const float x = MARGIN_X + key.col * (key_s + key_gap);
		const float y = keys_top + key.row * (key_s + key_gap);
		const float width = key.span * key_s + (key.span - 1) * key_gap;
		ui::begin_focus(r, x, y, width, key_s, theme::RADIUS_FIELD, key.focus, 1.0f);
		r.rounded_rect(x, y, width, key_s, theme::RADIUS_FIELD,
				mix(theme::BASE_300, theme::PRIMARY, 0.35f * key.focus).with_alpha(0.78f));
		Font &key_font = key.row == keys_.back().row || key.label == "Mode" ? fonts_.small : fonts_.body;
		std::string label = key.label;
		if (uppercase_ && label.size() == 1 && label[0] >= 'a' && label[0] <= 'z') label[0] -= 'a' - 'A';
		if (key.label == "ABC") label = uppercase_ ? "abc" : "ABC";
		if (key.label == "Mode") label = "Filter";
		const std::string key_label = key_font.ellipsize(label, width - S(10));
		r.text(key_font, key_label,
				x + (width - key_font.measure(key_label)) / 2,
				y + key_s / 2 + S(6), theme::BASE_CONTENT);
		ui::end_focus(r, x, y, width, key_s, theme::RADIUS_FIELD, key.focus);
	}
	}

	const std::string heading = playlist_open_ ? playlist_title_ : youtube_ui::search_mode_name(mode_);
	if (header_opacity > 0.001f) {
		r.push(0, 0, 1.0f, header_opacity);
		r.text(fonts_.section, fonts_.section.ellipsize(heading, view_w),
				results_x, S(190) - header_offset, theme::BASE_CONTENT);
		const std::string action_hint = resolving_ ? "Circle cancels  \xC2\xB7  Cross selects"
				: (playlist_open_ ? "Cross plays entry  \xC2\xB7  Circle returns to results"
				: (expanded ? "Cross opens or plays  \xC2\xB7  Circle edits search"
						: "Right opens results  \xC2\xB7  L2 system keyboard"));
		r.text(fonts_.small, action_hint, results_x, S(214) - header_offset, theme::BASE_CONTENT_MUTED);
		const std::string message = loading_ ? status_ :
				(resolving_ ? "Resolving YouTube playback\u2026" :
				(status_.empty() ? (card_focus_.empty() ? "Enter a query and choose Search" : "") : status_));
		if (!message.empty()) {
			const bool failed = !loading_ && !resolving_ &&
					(message.find("unavailable") != std::string::npos ||
					 message.find("No supported") != std::string::npos ||
					 message.find("failed") != std::string::npos ||
					 message.find("invalid") != std::string::npos ||
					 message.find("HTTP ") != std::string::npos ||
					 message.find("response") != std::string::npos);
			r.text(fonts_.body, fonts_.body.ellipsize(message, view_w - S(24)),
					results_x, S(248) - header_offset, failed ? theme::ERROR : theme::BASE_CONTENT_MUTED);
		}
		r.pop();
	}
	r.begin_clip(results_x - S(18), clip_top, view_w + S(36), bottom - S(12) - clip_top);
	for (size_t i = 0; i < card_focus_.size(); i++) {
		const int row = static_cast<int>(i / cols);
		const int col = static_cast<int>(i % cols);
		const float x = results_x + col * (card_w + card_gap);
		const float y = cards_top + row * row_step - (expanded ? result_scroll_ : 0.0f);
		if (y >= bottom - S(12) || y + card_h < clip_top) continue;
		Card card;
		if (!playlist_open_ && search_cards_[i].playlist) {
			const youtube::Playlist &playlist = playlists_[search_cards_[i].index];
			card.title = playlist.title;
			card.subtitle = playlist.channel;
			if (!playlist.count.empty()) card.subtitle += (card.subtitle.empty() ? "" : " \xC2\xB7 ") + playlist.count;
			if (!playlist.thumbnail.empty()) card.images.push_back(playlist.thumbnail);
			card.badge = "Playlist";
		} else {
			const youtube::Video &video = videos_[playlist_open_ ? i : search_cards_[i].index];
			card.title = video.title;
			card.subtitle = video.channel;
			if (!video.duration.empty()) card.subtitle += (card.subtitle.empty() ? "" : " \xC2\xB7 ") + video.duration;
			if (!video.thumbnail.empty()) card.images.push_back(video.thumbnail);
			card.badge = "YouTube";
		}
		card.focus = card_focus_[i];
		draw_card(r, fonts_, card, x, y, card_w, card_h);
	}
	r.end_clip();
	bar_.draw(r, fonts_);
}
