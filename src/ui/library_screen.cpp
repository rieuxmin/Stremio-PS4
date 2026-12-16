#include "library_screen.h"

#include "../core/profiles.h"
#include "../core/stremio.h"
#include "../platform/platform.h"
#include "components.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace {

using theme::S;

const float W = 1920;
const float MARGIN_X = 120;
const float VIEW_W = W - 2 * MARGIN_X;

int grid_columns() {
	return std::clamp((int)std::round(8.0f * theme::DEFAULT_UI_SCALE / theme::ui_scale()), 6, 10);
}

const char *SORT_LABELS[] = { "Recent", "A\xE2\x80\x93Z", "Most watched" }; // Stremio::LibrarySort order

// The filters last chosen, kept while the app runs (switching tabs recreates
// the screen).
std::string g_type;
int g_sort = (int)Stremio::LibrarySort::LAST_WATCHED;

std::string type_label(const std::string &type) {
	if (type == "movie") return "Movies";
	if (type == "series") return "Series";
	if (type == "tv") return "Live TV";
	if (type == "channel") return "Channels";
	if (type == "__calendar__") return "Calendar";
	std::string label = type;
	if (!label.empty()) label[0] = (char)toupper((unsigned char)label[0]);
	return label;
}

} // namespace

LibraryScreen::LibraryScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	rebuild(false);
}

// --- data -> chips and cards -------------------------------------------------------

void LibraryScreen::rebuild(bool keep_selection) {
	Stremio &s = stremio();
	const bool kids = profiles::kids_mode();
	seen_library_rev_ = s.library_rev;
	seen_notifications_rev_ = s.notifications_rev;
	seen_profile_rev_ = profiles::revision();
	seen_calendar_rev_ = s.calendar_rev;
	seen_kids_scan_rev_ = s.kids_scan_rev;
	if (kids) {
		select_mode_ = false;
		selected_ids_.clear();
		confirm_delete_chip_ = false;
		confirm_clear_all_ = false;
	}

	const std::vector<std::string> types = s.library_types();
	if (g_type != "__calendar__" && std::find(types.begin(), types.end(), g_type) == types.end()) {
		g_type.clear();
	}

	// Cards first so we know library count & valid selected_ids_.
	const std::string selected_id = keep_selection && selected_ < (int)cards_.size() ? cards_[selected_].meta_id : "";
	std::map<std::string, float> focus;
	for (const Card &c : cards_) focus[c.meta_id + ":" + c.subtitle] = c.focus;
	cards_.clear();
	status_.clear();
	status_is_error_ = false;
	std::set<std::string> valid_ids;
	if (!s.library_loaded()) {
		status_ = "Loading your library\xE2\x80\xA6";
	} else if (!s.library_error().empty()) {
		status_ = "Couldn't load your library: " + s.library_error();
		status_is_error_ = true;
	} else if (g_type == "__calendar__") {
		const auto &cal = s.calendar_episodes();
		for (const CalendarEpisode &ep : cal) {
			Card c;
			c.title = ep.series_name;
			c.subtitle = "S" + std::to_string(ep.season) + "\xC2\xB7" "E" + std::to_string(ep.episode) +
					(ep.episode_title.empty() ? "" : (" \xC2\xB7 " + ep.episode_title));
			if (ep.is_today) {
				c.badge = "TODAY \xC2\xB7 " + ep.released_date;
			} else if (ep.is_upcoming) {
				c.badge = "UPCOMING \xC2\xB7 " + ep.released_date;
			} else {
				c.badge = ep.released_date;
			}
			if (!ep.poster.empty()) c.images.push_back(ep.poster);
			if (!ep.thumbnail.empty()) c.images.push_back(ep.thumbnail);
			c.images.push_back("https://images.metahub.space/poster/medium/" + ep.meta_id + "/img");
			c.meta_id = ep.meta_id;
			c.type = "series";
			c.poster = ep.poster;
			auto f = focus.find(c.meta_id + ":" + c.subtitle);
			if (f != focus.end()) c.focus = f->second;
			cards_.push_back(c);
			valid_ids.insert(c.meta_id);
		}
		if (cards_.empty()) {
			status_ = kids && s.is_kids_scan_active()
					? "Checking age ratings for Kids Mode\xE2\x80\xA6"
					: "No upcoming or recent episodes found for series in your Library yet.";
		}
	} else {
		for (const LibraryItem *item : s.library(g_type, (Stremio::LibrarySort)g_sort)) {
			Card c;
			c.title = item->name;
			c.subtitle = item->episode_label();
			if (profiles::uses_local_watch_state()) {
				if (const LibraryItem *local = profiles::progress(item->id)) {
					if (local->is_in_continue_watching()) c.progress = local->progress();
				}
			} else if (item->is_in_continue_watching()) {
				c.progress = item->progress();
			}
			const int n = s.notification_count(item->id);
			if (n > 0) {
				c.badge = std::to_string(n) + " new";
			} else if (s.is_watched(item->id, item->video_id)) {
				c.badge = "\xE2\x9C\x93 Watched";
			}
			c.images = item->poster_images();
			c.meta_id = item->id;
			c.type = item->type;
			c.poster = item->poster;
			auto f = focus.find(c.meta_id + ":" + c.subtitle);
			if (f != focus.end()) c.focus = f->second;
			cards_.push_back(c);
			valid_ids.insert(c.meta_id);
		}
		if (cards_.empty()) {
			if (kids && s.is_kids_scan_active()) {
				status_ = "Checking library age ratings for Kids Mode\xE2\x80\xA6";
			} else if (kids) {
				status_ = "No Kids-approved titles in your library yet. Open a title and press \xE2\x96\xb3 to add it.";
			} else {
				status_ = "Your library is empty. Open a title and press \xE2\x96\xb3 to add it.";
			}
		}
	}

	// Prune any selected_ids_ that were removed.
	for (auto it = selected_ids_.begin(); it != selected_ids_.end();) {
		if (!s.in_library(*it)) it = selected_ids_.erase(it);
		else ++it;
	}
	if (cards_.empty() || g_type == "__calendar__") {
		select_mode_ = false;
		confirm_delete_chip_ = false;
	}

	selected_ = 0;
	for (size_t i = 0; i < cards_.size(); i++) {
		if (cards_[i].meta_id == selected_id) selected_ = (int)i;
	}

	// Chips: "All", one per type in the library, "Calendar", management chips, then sort orders.
	std::vector<Chip> chips;
	chips.push_back({ "All", "" });
	for (const std::string &t : types) chips.push_back({ type_label(t), t });
	chips.push_back({ "Calendar", "__calendar__" });

	if (!kids && !cards_.empty() && g_type != "__calendar__") {
		Chip sel_chip;
		sel_chip.action = CHIP_SELECT_MODE;
		sel_chip.label = select_mode_
				? (selected_ids_.empty() ? "Select: ON" : ("Selected (" + std::to_string(selected_ids_.size()) + ")"))
				: "Select";
		chips.push_back(sel_chip);

		bool all_selected = !cards_.empty();
		for (const Card &c : cards_) {
			if (!selected_ids_.count(c.meta_id)) { all_selected = false; break; }
		}
		Chip all_chip;
		all_chip.action = CHIP_SELECT_ALL;
		all_chip.label = all_selected ? "Deselect All" : "Select All";
		chips.push_back(all_chip);

		Chip del_chip;
		del_chip.action = CHIP_DELETE;
		del_chip.danger = true;
		if (!selected_ids_.empty()) {
			del_chip.label = confirm_delete_chip_
					? ("Confirm Delete (" + std::to_string(selected_ids_.size()) + ")")
					: ("Delete (" + std::to_string(selected_ids_.size()) + ")");
		} else {
			del_chip.label = confirm_delete_chip_ ? "Confirm Delete All" : "Delete Library";
		}
		chips.push_back(del_chip);
	}

	if (g_type != "__calendar__") {
		for (int i = 0; i < 3; i++) {
			Chip c;
			c.label = SORT_LABELS[i];
			c.sort = i;
			chips.push_back(c);
		}
	}

	const int prev_chip_idx = chip_;
	const ChipAction focused_action = (chip_ >= 0 && chip_ < (int)chips_.size()) ? chips_[chip_].action : CHIP_NONE;
	const std::string focused_chip = (chip_ >= 0 && chip_ < (int)chips_.size()) ? chips_[chip_].label : "";
	chip_ = 0;
	for (size_t i = 0; i < chips.size(); i++) {
		for (const Chip &old : chips_) {
			if ((old.action != CHIP_NONE && old.action == chips[i].action) ||
					(old.action == CHIP_NONE && old.label == chips[i].label)) {
				chips[i].focus = old.focus;
			}
		}
		if (focused_action != CHIP_NONE && chips[i].action == focused_action) chip_ = (int)i;
		else if (focused_action == CHIP_NONE && chips[i].label == focused_chip) chip_ = (int)i;
	}
	if (chip_ >= (int)chips.size()) chip_ = std::clamp(prev_chip_idx, 0, std::max(0, (int)chips.size() - 1));

	// Types + action chips from the left, after the title; sort orders against the right edge.
	const float chip_gap = S(10);
	float sort_x = W - MARGIN_X - S(250);
	for (auto it = chips.rbegin(); it != chips.rend() && it->sort >= 0; ++it) {
		it->w = ui::chip_width(fonts_.small, it->label);
		sort_x -= it->w;
		it->x = sort_x;
		sort_x -= chip_gap;
	}

	float x = MARGIN_X + fonts_.page_header.measure("Library") + S(28);
	const float max_left_x = std::max(x, sort_x - S(16));
	const float avail_w = std::max(S(40), max_left_x - x);

	float natural_w = 0;
	int left_count = 0;
	for (Chip &c : chips) {
		if (c.sort >= 0) continue;
		c.w = ui::chip_width(fonts_.body, c.label);
		natural_w += c.w + chip_gap;
		left_count++;
	}

	if (natural_w > avail_w && left_count > 0) {
		for (Chip &c : chips) {
			if (c.sort >= 0) continue;
			c.w = std::min(ui::chip_width(fonts_.small, c.label),
					std::max(S(40), (avail_w - left_count * chip_gap) / (float)left_count));
			c.w = std::clamp(c.w, S(40), avail_w);
		}
	}

	for (Chip &c : chips) {
		if (c.sort >= 0) continue;
		c.x = x;
		x += c.w + chip_gap;
	}
	chips_.swap(chips);

	// Before the user has moved, focus starts on the grid once it has cards.
	if (!user_moved_) zone_ = cards_.empty() ? FILTERS : GRID;
	if (zone_ == GRID && cards_.empty()) zone_ = FILTERS;
}

bool LibraryScreen::chip_active(const Chip &c) const {
	if (c.action == CHIP_SELECT_MODE) return select_mode_ || !selected_ids_.empty();
	if (c.action == CHIP_SELECT_ALL) {
		if (cards_.empty()) return false;
		for (const Card &card : cards_) {
			if (!selected_ids_.count(card.meta_id)) return false;
		}
		return true;
	}
	if (c.action == CHIP_DELETE) return confirm_delete_chip_;
	return c.sort >= 0 ? c.sort == g_sort : c.type == g_type;
}

void LibraryScreen::toggle_select_card(int idx) {
	if (idx < 0 || idx >= (int)cards_.size()) return;
	const std::string &id = cards_[idx].meta_id;
	if (selected_ids_.count(id)) {
		selected_ids_.erase(id);
	} else {
		selected_ids_.insert(id);
	}
	confirm_delete_chip_ = false;
	rebuild(true);
}

void LibraryScreen::toggle_select_all() {
	if (cards_.empty()) return;
	bool all_selected = true;
	for (const Card &c : cards_) {
		if (!selected_ids_.count(c.meta_id)) { all_selected = false; break; }
	}
	if (all_selected) {
		for (const Card &c : cards_) selected_ids_.erase(c.meta_id);
		bar_.show_toast("Deselected all library items");
	} else {
		select_mode_ = true;
		for (const Card &c : cards_) selected_ids_.insert(c.meta_id);
		bar_.show_toast("Selected all " + std::to_string(cards_.size()) + " library items");
	}
	confirm_delete_chip_ = false;
	rebuild(true);
}

void LibraryScreen::activate_chip() {
	if (chip_ < 0 || chip_ >= (int)chips_.size()) return;
	const Chip &c = chips_[chip_];
	if (c.action == CHIP_SELECT_MODE) {
		select_mode_ = !select_mode_;
		if (!select_mode_) selected_ids_.clear();
		confirm_delete_chip_ = false;
		bar_.show_toast(select_mode_
				? "Multi-select mode ON: press \xC3\x97 or \xE2\x96\xA1 on items to select"
				: "Multi-select mode OFF");
		rebuild(true);
		return;
	}
	if (c.action == CHIP_SELECT_ALL) {
		toggle_select_all();
		return;
	}
	if (c.action == CHIP_DELETE) {
		if (!confirm_delete_chip_) {
			confirm_delete_chip_ = true;
			confirm_delete_timer_ = 4.0f;
			bar_.show_toast("Press \xC3\x97 again within 4s to confirm deletion");
			rebuild(true);
			return;
		}
		confirm_delete_chip_ = false;
		confirm_delete_timer_ = 0;
		if (!selected_ids_.empty()) {
			const int count = (int)selected_ids_.size();
			std::vector<std::string> ids(selected_ids_.begin(), selected_ids_.end());
			selected_ids_.clear();
			select_mode_ = false;
			stremio().remove_from_library_bulk(ids);
			bar_.show_toast("Removed " + std::to_string(count) + (count == 1 ? " item" : " items") + " from Library");
		} else {
			const int count = stremio().clear_library(g_type);
			select_mode_ = false;
			bar_.show_toast("Deleted " + std::to_string(count) + " items from Library");
		}
		rebuild(true);
		return;
	}
	if (chip_active(c)) return;
	if (c.sort >= 0) g_sort = c.sort;
	else g_type = c.type;
	confirm_delete_chip_ = false;
	scroll_ = 0;
	rebuild(false);
}

void LibraryScreen::open_options_menu() {
	if (cards_.empty() || selected_ < 0 || selected_ >= (int)cards_.size()) return;
	options_open_ = true;
	options_index_ = 0;
	confirm_clear_all_ = false;
	rebuild_options_menu();
}

void LibraryScreen::rebuild_options_menu() {
	menu_options_.clear();
	if (cards_.empty() || selected_ < 0 || selected_ >= (int)cards_.size()) return;
	const Card &c = cards_[selected_];
	const bool is_sel = selected_ids_.count(c.meta_id) > 0;

	bool all_selected = !cards_.empty();
	for (const Card &card : cards_) {
		if (!selected_ids_.count(card.meta_id)) { all_selected = false; break; }
	}

	const LibraryItem *lib_item = stremio().library_item(c.meta_id);
	const std::string vid_id = (lib_item && !lib_item->video_id.empty()) ? lib_item->video_id : c.meta_id;
	const bool is_w = stremio().is_watched(c.meta_id, vid_id);

	menu_options_.push_back({
		MenuAction::TOGGLE_WATCHED,
		is_w ? "Mark as Unwatched" : "Mark as Watched",
		is_w ? "\xE2\x9C\x93 Currently Watched" : "Set watched badge",
		false
	});
	menu_options_.push_back({
		MenuAction::REMOVE_ITEM,
		"Remove from Library",
		"Delete \"" + fonts_.body.ellipsize(c.title, S(260)) + "\"",
		true
	});
	if (!profiles::kids_mode()) {
		menu_options_.push_back({
			MenuAction::TOGGLE_SELECT_ITEM,
			is_sel ? "Deselect Item" : "Select Item (Multi-Select)",
			is_sel ? "Selected" : "Mark for bulk delete",
			false
		});
		menu_options_.push_back({
			MenuAction::SELECT_ALL,
			all_selected ? "Deselect All Items" : ("Select All Items (" + std::to_string(cards_.size()) + ")"),
			all_selected ? "Clear selection" : "Select every title shown",
			false
		});
		if (!selected_ids_.empty()) {
			menu_options_.push_back({
				MenuAction::DELETE_SELECTED,
				"Delete Selected Items (" + std::to_string(selected_ids_.size()) + ")",
				"Remove all checked items",
				true
			});
		}
		const int total_lib = (int)stremio().library("", Stremio::LibrarySort::LAST_WATCHED).size();
		menu_options_.push_back({
			MenuAction::DELETE_ENTIRE_LIBRARY,
			confirm_clear_all_
					? ("Confirm: Delete Entire Library (" + std::to_string(total_lib) + " items)")
					: ("Delete Entire Library (" + std::to_string(total_lib) + " items)\xE2\x80\xA6"),
			confirm_clear_all_ ? "Press \xC3\x97 again to wipe library" : "Remove all saved titles",
			true
		});
	}
	menu_options_.push_back({
		MenuAction::OPEN_DETAILS,
		"Open Title Details",
		"Episodes, streams & cast",
		false
	});
	menu_options_.push_back({
		MenuAction::CLOSE_MENU,
		"Cancel",
		"Press \xE2\x97\x8B",
		false
	});
	if (options_index_ >= (int)menu_options_.size()) {
		options_index_ = std::max(0, (int)menu_options_.size() - 1);
	}
}

void LibraryScreen::execute_menu_option() {
	if (options_index_ < 0 || options_index_ >= (int)menu_options_.size()) return;
	const MenuAction act = menu_options_[options_index_].action;
	switch (act) {
		case MenuAction::TOGGLE_WATCHED: {
			if (selected_ >= 0 && selected_ < (int)cards_.size()) {
				const Card &c = cards_[selected_];
				const LibraryItem *lib_item = stremio().library_item(c.meta_id);
				const std::string vid_id = (lib_item && !lib_item->video_id.empty()) ? lib_item->video_id : c.meta_id;
				MetaItem m;
				m.id = c.meta_id;
				m.type = c.type;
				m.name = c.title;
				m.poster = c.poster;
				const bool now_w = stremio().toggle_watched(m, vid_id);
				options_open_ = false;
				bar_.show_toast(now_w ? ("Marked \"" + c.title + "\" as Watched \xE2\x9C\x93")
						: ("Marked \"" + c.title + "\" as Unwatched"));
				rebuild(true);
			}
			break;
		}
		case MenuAction::REMOVE_ITEM: {
			if (selected_ >= 0 && selected_ < (int)cards_.size()) {
				const std::string title = cards_[selected_].title;
				const std::string id = cards_[selected_].meta_id;
				selected_ids_.erase(id);
				stremio().remove_from_library(id);
				options_open_ = false;
				bar_.show_toast("Removed \"" + title + "\" from Library");
				rebuild(true);
			}
			break;
		}
		case MenuAction::TOGGLE_SELECT_ITEM: {
			select_mode_ = true;
			toggle_select_card(selected_);
			options_open_ = false;
			break;
		}
		case MenuAction::SELECT_ALL: {
			toggle_select_all();
			rebuild_options_menu();
			break;
		}
		case MenuAction::DELETE_SELECTED: {
			if (!selected_ids_.empty()) {
				const int count = (int)selected_ids_.size();
				std::vector<std::string> ids(selected_ids_.begin(), selected_ids_.end());
				selected_ids_.clear();
				select_mode_ = false;
				stremio().remove_from_library_bulk(ids);
				options_open_ = false;
				bar_.show_toast("Deleted " + std::to_string(count) + " selected items from Library");
				rebuild(true);
			}
			break;
		}
		case MenuAction::DELETE_ENTIRE_LIBRARY: {
			if (!confirm_clear_all_) {
				confirm_clear_all_ = true;
				rebuild_options_menu();
				return;
			}
			selected_ids_.clear();
			select_mode_ = false;
			const int count = stremio().clear_library("");
			options_open_ = false;
			confirm_clear_all_ = false;
			bar_.show_toast("Deleted entire library (" + std::to_string(count) + " items)");
			rebuild(false);
			break;
		}
		case MenuAction::OPEN_DETAILS: {
			options_open_ = false;
			if (selected_ >= 0 && selected_ < (int)cards_.size()) {
				Card c = cards_[selected_];
				if (const LibraryItem *item = stremio().library_item(c.meta_id)) c.images = item->landscape_images();
				open_details(c, fonts_, navigator_);
			}
			break;
		}
		case MenuAction::CLOSE_MENU:
			options_open_ = false;
			break;
	}
}

// --- input --------------------------------------------------------------------------

void LibraryScreen::move(int dx, int dy) {
	const int count = (int)cards_.size();
	const int cols = grid_columns();
	switch (zone_) {
		case FILTERS:
			chip_ = std::clamp(chip_ + dx, 0, (int)chips_.size() - 1);
			if (dy > 0) zone_ = count > 0 ? GRID : BAR;
			break;
		case GRID: {
			const int row = selected_ / cols, last_row = (count - 1) / cols;
			if (dx != 0) { // stays within the row
				const int target = selected_ + dx;
				if (target >= 0 && target < count && target / cols == row) selected_ = target;
			} else if (dy < 0) {
				if (row > 0) selected_ -= cols;
				else zone_ = FILTERS;
			} else if (dy > 0) {
				if (row < last_row) selected_ = std::min(selected_ + cols, count - 1);
				else zone_ = BAR;
			}
			break;
		}
		case BAR: // left/right handled by the bar
			if (dy < 0) zone_ = count > 0 ? GRID : FILTERS;
			break;
	}
}

void LibraryScreen::update(double dt, uint32_t pressed) {
	Stremio &s = stremio();
	if (s.library_rev != seen_library_rev_ || s.notifications_rev != seen_notifications_rev_ ||
			s.calendar_rev != seen_calendar_rev_ || seen_profile_rev_ != profiles::revision() ||
			s.kids_scan_rev != seen_kids_scan_rev_) {
		rebuild(true);
	}

	if (confirm_delete_timer_ > 0) {
		confirm_delete_timer_ -= (float)dt;
		if (confirm_delete_timer_ <= 0) {
			confirm_delete_timer_ = 0;
			confirm_delete_chip_ = false;
			rebuild(true);
		}
	}

	if (options_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			options_open_ = false;
			confirm_clear_all_ = false;
			return;
		}
		if (pressed & platform::BUTTON_UP) {
			options_index_ = (options_index_ - 1 + (int)menu_options_.size()) % (int)menu_options_.size();
			confirm_clear_all_ = false;
			rebuild_options_menu();
		}
		if (pressed & platform::BUTTON_DOWN) {
			options_index_ = (options_index_ + 1) % (int)menu_options_.size();
			confirm_clear_all_ = false;
			rebuild_options_menu();
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			execute_menu_option();
		}
		return;
	}

	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;
	if (zone_ == BAR && bar_.handle_focused(pressed, fonts_, navigator_)) return;

	if ((pressed & platform::BUTTON_OPTIONS) && !cards_.empty()) {
		open_options_menu();
		return;
	}

	if (zone_ == GRID && !cards_.empty() && !profiles::kids_mode()) {
		if (pressed & platform::BUTTON_SQUARE) {
			select_mode_ = true;
			toggle_select_card(selected_);
			return;
		}
		if (pressed & platform::BUTTON_TRIANGLE) {
			toggle_select_all();
			return;
		}
		if ((pressed & platform::BUTTON_BACK) && (select_mode_ || !selected_ids_.empty())) {
			select_mode_ = false;
			selected_ids_.clear();
			confirm_delete_chip_ = false;
			bar_.show_toast("Cleared selection");
			rebuild(true);
			return;
		}
	}

	if (zone_ != BAR && (pressed & platform::BUTTON_LEFT)) move(-1, 0);
	if (zone_ != BAR && (pressed & platform::BUTTON_RIGHT)) move(1, 0);
	if (pressed & platform::BUTTON_UP) move(0, -1);
	if (pressed & platform::BUTTON_DOWN) move(0, 1);
	if (pressed & platform::DIRECTIONS) user_moved_ = true;
	if (pressed & platform::BUTTON_ACCEPT) {
		if (zone_ == FILTERS) {
			activate_chip();
		} else if (zone_ == GRID && !cards_.empty()) {
			if (select_mode_) {
				toggle_select_card(selected_);
			} else {
				Card c = cards_[selected_];
				// The details backdrop is landscape artwork, not the poster.
				if (const LibraryItem *item = s.library_item(c.meta_id)) c.images = item->landscape_images();
				open_details(c, fonts_, navigator_);
			}
		}
	}

	const int cols = grid_columns();
	const float gap = S(28), row_gap = S(20);
	const float card_w = (VIEW_W - (cols - 1) * gap) / cols;
	const float card_h = card_w * 1.5f;
	const float cell_h = card_h + POSTER_CAPTION_H;
	const float pitch = cell_h + row_gap;
	const float grid_top = S(150);
	const float hint_reserve = scroll_ < S(8) && zone_ != BAR ? S(50) : S(12);
	const float view_h = bar_.content_bottom() - grid_top - hint_reserve;

	for (int i = 0; i < (int)chips_.size(); i++) {
		chips_[i].focus = ui::approach(chips_[i].focus, (zone_ == FILTERS && i == chip_) ? 1.0f : 0.0f, dt);
	}
	for (int i = 0; i < (int)cards_.size(); i++) {
		cards_[i].focus = ui::approach(cards_[i].focus, (zone_ == GRID && i == selected_) ? 1.0f : 0.0f, dt);
	}
	if (zone_ == GRID) scroll_ = ui::follow(scroll_, (selected_ / cols) * pitch, cell_h, view_h, dt);
	else if (zone_ == FILTERS) scroll_ = ui::approach(scroll_, 0.0f, dt);
	bar_.update(dt, zone_ == BAR, scroll_ < S(8));
}

// --- drawing --------------------------------------------------------------------------

void LibraryScreen::draw(Renderer &r) {
	const int cols = grid_columns();
	const float gap = S(28), row_gap = S(20);
	const float card_w = (VIEW_W - (cols - 1) * gap) / cols;
	const float card_h = card_w * 1.5f;
	const float cell_h = card_h + POSTER_CAPTION_H;
	const float pitch = cell_h + row_gap;
	const float grid_top = S(150);
	const float chip_h = S(52), chips_cy = S(78);
	const float bottom = bar_.content_bottom();
	const float hint_reserve = scroll_ < S(8) && zone_ != BAR ? S(50) : S(12);

	if (!status_.empty()) {
		r.text(fonts_.body, fonts_.body.ellipsize(status_, VIEW_W), MARGIN_X, grid_top + S(40),
				status_is_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	}
	// The focused card last, so it overlaps its neighbours.
	r.begin_clip(MARGIN_X - S(40), S(102), VIEW_W + S(80), bottom - S(102) - hint_reserve);
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < (int)cards_.size(); i++) {
			if ((pass == 0) == (cards_[i].focus > 0.5f)) continue;
			const float x = MARGIN_X + (i % cols) * (card_w + gap);
			const float y = grid_top + (i / cols) * pitch - scroll_;
			if (y > bottom || y + cell_h < S(102)) continue; // off screen: don't load its art
			draw_poster(r, fonts_, cards_[i], x, y, card_w, card_h);

			const bool is_checked = selected_ids_.count(cards_[i].meta_id) > 0;
			if (select_mode_ || is_checked) {
				const float bx = x + S(10), by = y + S(10);
				if (is_checked) {
					ui::badge(r, fonts_.small, "\xE2\x9C\x93 SELECTED", bx, by, theme::PRIMARY, theme::PRIMARY_CONTENT);
				} else {
					ui::badge(r, fonts_.small, "SELECT", bx, by, rgb(0x000000, 0.65f), theme::BASE_CONTENT_MUTED);
				}
			}
		}
	}
	r.end_clip();

	const float header_opacity = std::clamp(1.0f - scroll_ / S(80), 0.0f, 1.0f);
	if (header_opacity > 0.001f) {
	r.push(0, 0, 1.0f, header_opacity);
	ui::glass_panel(r, MARGIN_X - S(18), S(16), VIEW_W + S(36), grid_top - S(34),
			theme::RADIUS_BOX, theme::BASE_200, 0.90f, theme::BASE_300);
	r.text(fonts_.page_header, "Library", MARGIN_X, S(96), theme::BASE_CONTENT);
	for (int pass = 0; pass < 2; pass++) { // the focused chip last, over its neighbours
		for (const Chip &c : chips_) {
			if ((pass == 0) == (c.focus > 0.5f)) continue;
			const Color ring = c.danger ? theme::ERROR : theme::PRIMARY;
			Font &cf = (c.sort < 0 && c.w >= ui::chip_width(fonts_.body, c.label) - 1.0f) ? fonts_.body : fonts_.small;
			ui::chip(r, cf, c.label, c.x, chips_cy - chip_h / 2, c.w, chip_h, chip_active(c), c.focus, ring);
		}
	}
	r.pop();
	}

	// Bottom hints bar above the tab bar when cards exist
	if (!cards_.empty() && zone_ != BAR && scroll_ < S(8)) {
		const float hint_y = tabs::CONTENT_BOTTOM - S(16);
		r.rect(0, hint_y - S(30), W, S(38), theme::BASE_100.with_alpha(0.88f));
		std::vector<ui::Hint> h = {
			{ "\xC3\x97", select_mode_ ? "Toggle Select" : "Open Details" },
			{ "OPTIONS", "Item Menu / Remove" }
		};
		if (!profiles::kids_mode()) {
			h.push_back({ "\xE2\x96\xA1", "Select Item" });
			h.push_back({ "\xE2\x96\xB3", "Select All" });
		}
		ui::hints(r, fonts_.small, h, MARGIN_X, hint_y);
	}

	bar_.draw(r, fonts_);
	if (options_open_) {
		draw_options_modal(r);
	}
}

void LibraryScreen::draw_options_modal(Renderer &r) {
	if (cards_.empty() || selected_ < 0 || selected_ >= (int)cards_.size()) return;
	const Card &c = cards_[selected_];

	r.rect(0, 0, 1920, 1080, rgb(0x000000, 0.76f));

	const float row_h = S(56), row_gap = S(10);
	const float modal_w = S(780);
	const float modal_h = S(160) + (int)menu_options_.size() * (row_h + row_gap) + S(54);
	const float mx = (1920 - modal_w) / 2;
	const float my = (1080 - modal_h) / 2;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.97f, theme::PRIMARY);

	ui::badge(r, fonts_.small, "LIBRARY ITEM OPTIONS", mx + S(32), my + S(26), theme::PRIMARY, theme::PRIMARY_CONTENT);
	r.text(fonts_.card_title, fonts_.card_title.ellipsize(c.title, modal_w - S(64)), mx + S(32), my + S(82), theme::BASE_CONTENT);
	r.text(fonts_.small, "Manage this title or bulk-edit your Stremio library", mx + S(32), my + S(108), theme::BASE_CONTENT_MUTED);

	const float list_x = mx + S(32), list_y = my + S(130);
	const float list_w = modal_w - S(64);
	for (int i = 0; i < (int)menu_options_.size(); i++) {
		const MenuOption &opt = menu_options_[i];
		const float ry = list_y + i * (row_h + row_gap);
		const bool is_sel = (i == options_index_);
		const Color active_bg = opt.danger ? theme::ERROR : theme::PRIMARY;
		const Color bg = is_sel ? active_bg : (opt.danger ? mix(theme::BASE_300, theme::ERROR, 0.16f) : theme::BASE_300);
		const Color fg = is_sel ? (opt.danger ? rgb(0xFFFFFF) : theme::PRIMARY_CONTENT) : (opt.danger ? theme::ERROR : theme::BASE_CONTENT);
		const Color sub_fg = is_sel ? fg.with_alpha(0.85f) : theme::BASE_CONTENT_MUTED;

		r.rounded_rect(list_x, ry, list_w, row_h, theme::RADIUS_FIELD, bg);
		r.text(fonts_.body, opt.label, list_x + S(22), ry + row_h / 2 + S(7), fg);
		const float vw = fonts_.small.measure(opt.value);
		r.text(fonts_.small, opt.value, list_x + list_w - S(22) - vw, ry + row_h / 2 + S(6), sub_fg);
	}

	ui::hints(r, fonts_.small,
			{ { "\xE2\x96\xB2 \xE2\x96\xBC", "Navigate" },
			  { "\xC3\x97", "Confirm Action" },
			  { "\xE2\x97\x8B / OPTIONS", "Close" } },
			mx + S(32), my + modal_h - S(22));
}
