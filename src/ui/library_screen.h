// Library tab (stremio-core LibraryWithFilters): every title in the user's
// library as a poster grid, filtered by type (All / Movies / Series / ...)
// and sorted by last watched, name or times watched.
// Includes an Options submenu (BUTTON_OPTIONS) for removing items, multi-select,
// Select All, and deleting the entire library.
#pragma once

#include "card.h"
#include "screen.h"
#include "tab_bar.h"

#include <set>
#include <string>
#include <vector>

class LibraryScreen : public Screen {
public:
	LibraryScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

private:
	enum Zone { FILTERS, GRID, BAR };
	enum ChipAction {
		CHIP_NONE = 0,
		CHIP_SELECT_MODE = 1,
		CHIP_SELECT_ALL = 2,
		CHIP_DELETE = 3
	};
	// A pill of the filter row: a type ("" = all), a sort order, or a library action.
	struct Chip {
		std::string label, type;
		int sort = -1; // a Stremio::LibrarySort, or -1 for a type/action chip
		ChipAction action = CHIP_NONE;
		bool danger = false;
		float x = 0, w = 0, focus = 0;
	};
	enum class MenuAction {
		TOGGLE_WATCHED = 0,
		REMOVE_ITEM,
		TOGGLE_SELECT_ITEM,
		SELECT_ALL,
		DELETE_SELECTED,
		DELETE_ENTIRE_LIBRARY,
		OPEN_DETAILS,
		CLOSE_MENU
	};
	struct MenuOption {
		MenuAction action;
		std::string label;
		std::string value;
		bool danger = false;
	};

	// Rebuilds the chips and cards from the library; `keep_selection` keeps
	// the focused title (by id) when it's still there.
	void rebuild(bool keep_selection);
	void move(int dx, int dy);
	void activate_chip();
	bool chip_active(const Chip &c) const;
	void open_options_menu();
	void rebuild_options_menu();
	void execute_menu_option();
	void toggle_select_card(int idx);
	void toggle_select_all();
	void draw_options_modal(Renderer &r);

	Fonts &fonts_;
	Navigator &navigator_;
	tabs::TabBar bar_{ tabs::LIBRARY };
	std::vector<Chip> chips_;
	std::vector<Card> cards_;
	Zone zone_ = GRID;
	bool user_moved_ = false;
	int chip_ = 0, selected_ = 0;
	float scroll_ = 0;
	std::string status_; // instead of the grid: loading, error, empty
	bool status_is_error_ = false;
	int seen_library_rev_ = -1, seen_notifications_rev_ = -1, seen_calendar_rev_ = -1;
	int seen_profile_rev_ = -1;
	int seen_kids_scan_rev_ = -1;

	bool select_mode_ = false;
	std::set<std::string> selected_ids_;
	bool confirm_delete_chip_ = false;
	float confirm_delete_timer_ = 0;

	bool options_open_ = false;
	int options_index_ = 0;
	bool confirm_clear_all_ = false;
	std::vector<MenuOption> menu_options_;
};
