// Multilingual Internationalization (i18n) for Stremio PS4
// Provides native strings for 28 languages worldwide.
#pragma once

#include <string>
#include <vector>

namespace i18n {

enum class StringId {
	// Tabs
	TAB_HOME = 0,
	TAB_DISCOVER,
	TAB_LIBRARY,
	TAB_SEARCH,
	TAB_ADDONS,
	TAB_SETTINGS,

	// Common actions & buttons
	SELECT,
	BACK,
	CLOSE,
	CANCEL,
	CONFIRM,
	CLEAR,
	SEARCH_ACTION,
	DELETE_ACTION,
	REMOVE,
	ENTER,
	SPACE,
	BACKSPACE,
	OPTIONS,

	// Player
	PLAY,
	PAUSE,
	PLAY_PAUSE,
	SEEK,
	VOLUME,
	VOLUME_MUTE,
	AUDIO_AND_SUBS,
	SUBTITLES,
	AUDIO,
	SUBTITLE_OFF,
	IN_THE_VIDEO,
	NONE_IN_VIDEO,
	LOADING,
	BUFFERING,
	PAUSED,
	FAILED_TO_PLAY,
	UP_NEXT,
	NEXT_EPISODE,
	PLAY_NOW,
	DISMISS,
	ARE_YOU_STILL_WATCHING,
	CONTINUE_WATCHING,
	STOP_AND_BROWSE,
	STILL_WATCHING_CHECK,
	LOW_BRIGHTNESS_SLEEP,
	CHOOSE_ANOTHER_STREAM,

	// Details
	IN_LIBRARY,
	ADD_LIBRARY,
	REMOVE_LIBRARY,
	PLAY_TRAILER,
	SEASON,
	EPISODE,
	SPECIALS,
	DIRECTOR,
	CAST,
	SEE_MORE,
	CAST_AND_CREW,
	YOU_MIGHT_ALSO_ENJOY,
	SELECT_STREAM,
	SELECT_EPISODE,
	ARED,
	SPOILER_BLUR,

	// Library
	ALL,
	MOVIES,
	SERIES,
	OTHER,
	SORT_LAST_WATCHED,
	SORT_NAME,
	SORT_TIMES_WATCHED,
	SELECT_ALL,
	DESELECT_ALL,
	DELETE_SELECTED,
	DELETE_ENTIRE_LIBRARY,
	LIBRARY_EMPTY,
	LIBRARY_EMPTY_SUB,
	OPTIONS_SUBMENU,
	REMOVE_FROM_LIBRARY,

	// Search
	SEARCH_HINT,
	SEARCH_PERSON_ONLY,
	SEARCH_ALL,
	CLEARED_SEARCH,
	RESULTS_FOR,
	NO_RESULTS,

	// Settings & Submenus
	LANGUAGE,
	ACCOUNT_AND_SESSION,
	INTERFACE_AND_THEME,
	PLAYBACK_AND_SUBS,
	SCREENSAVER_AND_WATCHING,
	STORAGE_AND_CACHE,
	UI_SCALE,
	HOME_ROW_SCALE,
	DISPLAY_RESOLUTION,
	COLOR_SCHEME,
	CUSTOM_THEME_STUDIO,
	APP_TEXT_COLOR,
	DETAILS_LAYOUT,
	BLUR_UNWATCHED_EPS,
	VIDEO_DECODER,
	AUTOPLAY_NEXT_EPISODE,
	NEXT_VIDEO_POPUP_SEC,
	SUBTITLE_SIZE,
	SUBTITLE_COLOR,
	SUBTITLE_STYLE,
	SUBTITLE_DELAY,
	SCREENSAVER_ENABLE,
	IDLE_TIMER,
	SWITCH_INTERVAL,
	SLEEP_BRIGHTNESS,
	TEST_SCREENSAVER,
	STILL_WATCHING_ENABLE,
	MAX_CONSECUTIVE_EPS,
	STILL_WATCHING_TIMEOUT,
	DISK_CACHE_LIMIT,
	PURGE_IMAGE_CACHE,
	SIGN_OUT,
	ENABLED,
	DISABLED,
	DEFAULT_PRESET,
	BACK_TO_CATEGORIES,

	// Screensaver HUD
	WAKE_HINT,

	TOTAL_STRINGS
};

struct LanguageDef {
	const char *code;        // e.g. "en", "es", "fr", "de"
	const char *native_name; // e.g. "English", "Español", "Français", "Deutsch"
	const char *english_name;// e.g. "English", "Spanish", "French", "German"
};

int language_count();
int current_language_index();
const LanguageDef &language_def(int index);
const LanguageDef &current_language();
void set_language(int index, bool save = true);
void set_language_by_code(const std::string &code, bool save = true);

// Get translated UTF-8 string for the current language
const char *t(StringId id);

// Get translated UTF-8 string for a specific language index (0..language_count()-1)
const char *t_for_lang(int lang_index, StringId id);

// Translate any UI string, phrase, or dynamic label into the current language
std::string translate_text(const std::string &utf8);

// Convenience wrapper returning std::string
inline std::string tr(StringId id) {
	return t(id);
}

} // namespace i18n
