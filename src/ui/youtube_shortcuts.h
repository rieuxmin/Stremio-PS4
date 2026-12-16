#pragma once

#include "../platform/platform.h"

#include <algorithm>

namespace youtube_ui {

enum class KeyboardShortcut { NONE, SPACE, BACKSPACE, CLEAR };

enum class SearchMode { VIDEOS, POPULAR, PLAYLISTS, ALL, PLAYLIST_ID };

enum class GridExit { NONE, KEYBOARD, BOTTOM };
struct GridMove { int selected; GridExit exit; };

inline GridMove move_result_grid(int selected, int count, int columns, int dx, int dy) {
	if (count <= 0 || columns <= 0) return {0, GridExit::KEYBOARD};
	selected = std::clamp(selected, 0, count - 1);
	const int row = selected / columns;
	if (dx != 0) {
		if (dx < 0 && selected % columns == 0) return {selected, GridExit::KEYBOARD};
		const int target = selected + dx;
		if (target >= 0 && target < count && target / columns == row) selected = target;
		return {selected, GridExit::NONE};
	}
	const int target = selected + dy * columns;
	if (target >= 0 && target < count) return {target, GridExit::NONE};
	if (dy > 0 && row < (count - 1) / columns) return {count - 1, GridExit::NONE};
	if (dy < 0) return {selected, GridExit::KEYBOARD};
	return {selected, dy > 0 ? GridExit::BOTTOM : GridExit::NONE};
}

inline SearchMode next_search_mode(SearchMode mode) {
	switch (mode) {
		case SearchMode::VIDEOS: return SearchMode::POPULAR;
		case SearchMode::POPULAR: return SearchMode::PLAYLISTS;
		case SearchMode::PLAYLISTS: return SearchMode::ALL;
		case SearchMode::ALL: return SearchMode::PLAYLIST_ID;
		case SearchMode::PLAYLIST_ID: return SearchMode::VIDEOS;
	}
	return SearchMode::VIDEOS;
}

inline const char *search_mode_name(SearchMode mode) {
	switch (mode) {
		case SearchMode::VIDEOS: return "Videos";
		case SearchMode::POPULAR: return "Popular videos";
		case SearchMode::PLAYLISTS: return "Playlists";
		case SearchMode::ALL: return "Videos and playlists";
		case SearchMode::PLAYLIST_ID: return "Playlist ID / URL";
	}
	return "Videos";
}

inline bool searches_videos(SearchMode mode) {
	return mode == SearchMode::VIDEOS || mode == SearchMode::POPULAR || mode == SearchMode::ALL;
}

inline bool searches_playlists(SearchMode mode) {
	return mode == SearchMode::PLAYLISTS || mode == SearchMode::ALL;
}

// DualShock 4 keyboard bindings: Triangle=space, Square=backspace,
// Circle=clear. Cross remains the focused-key/select action.
inline KeyboardShortcut keyboard_shortcut(uint32_t pressed) {
	if (pressed & platform::BUTTON_TRIANGLE) return KeyboardShortcut::SPACE;
	if (pressed & platform::BUTTON_SQUARE) return KeyboardShortcut::BACKSPACE;
	if (pressed & platform::BUTTON_BACK) return KeyboardShortcut::CLEAR;
	return KeyboardShortcut::NONE;
}

} // namespace youtube_ui
