// Settings tab organized into six submenus:
// 1. Display & Interface
// 2. Playback & Autoplay
// 3. Subtitles
// 4. Clock & Screensaver
// 5. Storage & Image Disk Cache
// 6. Account, Language & Updates
#pragma once

#include "components.h"
#include "screen.h"
#include "tab_bar.h"
#include "theme.h"
#include "theme_picker.h"

#include <string>
#include <vector>

class SettingsScreen : public Screen {
public:
	SettingsScreen(Fonts &fonts, Navigator &nav);
	~SettingsScreen() override;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

private:
	enum class Submenu {
		ROOT = 0,
		INTERFACE,
		PLAYBACK,
		SCREENSAVER,
		STORAGE,
		ACCOUNT,
		SUBTITLES
	};

	enum class ActionId {
		NONE = 0,
		OPEN_INTERFACE,
		OPEN_PLAYBACK,
		OPEN_SUBTITLES,
		OPEN_SCREENSAVER,
		OPEN_STORAGE,
		OPEN_ACCOUNT,
		BACK_TO_ROOT,
		// 1. Interface, Theme & Layout
		DISPLAY_RES,
		UI_SCALE,
		HOME_SCALE,
		COLOR_SCHEME,
		TEXT_COLOR,
		DETAILS_LAYOUT,
		BLUR_UNWATCHED,
		// 2. Playback, Autoplay & Subtitles
		VIDEO_BACKEND,
		AUTOPLAY_NEXT,
		NEXT_POPUP_DURATION,
		STILL_WATCHING_TOGGLE,
		STILL_WATCHING_EPISODES,
		STILL_WATCHING_TIMEOUT,
		SPONSORBLOCK,
		SUBTITLE_SIZE,
		SUBTITLE_COLOR,
		SUBTITLE_STYLE,
		SUBTITLE_BG_OPACITY,
		SUBTITLE_VERTICAL_OFFSET,
		SUBTITLE_DELAY,
		// 3. Clock & 1080p Space Screensaver
		CLOCK_TOGGLE,
		CLOCK_FORMAT,
		CLOCK_OFFSET_HOURS,
		CLOCK_OFFSET_MINUTES,
		SCREENSAVER_TOGGLE,
		WALLPAPER_NATURE,
		WALLPAPER_SPACE,
		WALLPAPER_ART,
		WALLPAPER_MUSIC,
		WALLPAPER_CARS,
		WALLPAPER_REFRESH_INTERVAL,
		IDLE_SLEEP_MINUTES,
		SCREENSAVER_BRIGHTNESS,
		PREVIEW_SCREENSAVER,
		REFRESH_WALLPAPERS,
		WALLPAPER_CREDITS,
		// 4. Storage & Image Disk Cache
		CACHE_LIMIT,
		CLEAR_CACHE,
		// 5. Account, Language & Updates
		LANGUAGE,
		APP_UPDATES,
		SIGN_OUT
	};

	struct Item {
		ActionId id = ActionId::NONE;
		std::string label;
		std::string subtitle; // used on ROOT category cards
		std::string value;
		bool danger = false;       // daisyUI btn-error look (sign-out confirmation)
		bool slider = false;       // draws a progress slider bar alongside the value
		bool swatches = false;     // draws color scheme preview swatches alongside the value
		bool text_swatch = false;  // draws text color preview dot alongside the value
		bool aspect_badge = false; // draws display aspect badge alongside the value
		bool back_row = false;     // styled back-to-categories row
		float slider_progress = 0;
		float focus = 0;
	};

	void enter_submenu(Submenu sub);
	void return_to_root();
	void refresh_items();
	void activate();
	void step_left_right(int dir);
	void step_scale(int delta_pct);
	void step_home_scale(int delta_pct);
	void step_resolution(int delta);
	void step_scheme(int delta);
	void open_text_wheel();
	void load_text_hsv();
	void apply_text_hsv();

	Fonts &fonts_;
	Navigator &navigator_;
	tabs::TabBar bar_{ tabs::SETTINGS };
	Submenu submenu_ = Submenu::ROOT;
	int root_index_ = 0;
	std::vector<Item> items_;
	int index_ = 0;
	float scroll_ = 0;
	bool on_bar_ = false;
	float sign_out_armed_ = 0; // seconds left to confirm sign-out
	bool avplayer_ = false;
	bool autoplay_ = true;
	bool theme_modal_open_ = false;
	int preview_scheme_ = 0;
	theme::CustomPalette theme_draft_{};
	int theme_row_ = 0;
	bool theme_advanced_ = false;
	bool theme_picker_open_ = false;
	ThemePicker theme_picker_{};
	int theme_picker_texture_h_ = -1;
	Texture theme_picker_texture_{};
	Texture theme_hue_texture_{};
	bool theme_hue_texture_attempted_ = false;
	bool res_modal_open_ = false;
	int preview_res_ = 0;
	float res_scroll_ = 0;
	bool lang_modal_open_ = false;
	int preview_lang_ = 0;
	float lang_scroll_ = 0;
	bool update_modal_open_ = false;
	bool sponsor_consent_open_ = false;
	bool wallpaper_credits_open_ = false;
	float wallpaper_credits_scroll_ = 0;
	int wallpaper_credit_index_ = 0;

	// Custom App Text Color Wheel state
	bool text_wheel_open_ = false;
	int studio_control_ = 0;   // 0=Hue, 1=Sat, 2=Val, 3=Swatches
	int studio_h_ = 220;
	int studio_s_ = 80;
	int studio_v_ = 90;
	int studio_swatch_ = 0;

	void draw_theme_modal(Renderer &r);
	void release_theme_picker_texture();
	void draw_text_wheel_modal(Renderer &r);
	void draw_resolution_modal(Renderer &r);
	void draw_language_modal(Renderer &r);
	void draw_update_modal(Renderer &r);
	void draw_sponsor_consent(Renderer &r);
	void draw_wallpaper_credits(Renderer &r);
};
