// Design tokens, preset color themes, and custom app text color.
// Screens use these semantic tokens dynamically updated when switching themes.
#pragma once

#include "../render/renderer.h"

#include <string>

namespace theme {

// Base: the backdrop and surfaces above it.
extern Color BASE_100;           // backdrop canvas
extern Color BASE_200;           // frosted cards, list rows, keys, fields
extern Color BASE_300;           // elevated containers, glass rims, kbd caps
extern Color BASE_CONTENT;
extern Color BASE_CONTENT_MUTED;

extern Color PRIMARY;            // focus, active tab, progress
extern Color PRIMARY_CONTENT;
extern Color SECONDARY;          // focus on an active item
extern Color SECONDARY_CONTENT;
extern Color ACCENT;             // badges, "in use", toasts
extern Color ACCENT_CONTENT;
extern Color WARNING;
extern Color WARNING_CONTENT;
extern Color ERROR;
extern Color ERROR_CONTENT;

constexpr int PREBUILT_SCHEME_COUNT = 10;

int color_scheme_count();
int color_scheme_index();
const char *color_scheme_name(int index);
const char *color_scheme_tagline(int index);
void set_color_scheme(int index, bool save = true);

struct SchemePreview {
	const char *name;
	const char *tagline;
	Color base_100, base_200, base_300, base_content;
	Color primary, primary_content, secondary, secondary_content, accent, accent_content;
};
SchemePreview color_scheme_preview(int index);

struct CustomPalette {
	uint32_t background, surface, elevated, primary, secondary, accent, warning, error;
};
CustomPalette palette_for_scheme(int index);
CustomPalette active_palette();
bool custom_palette_active();
bool palette_is_readable(const CustomPalette &palette);
SchemePreview palette_preview(int index, const CustomPalette &palette);
bool apply_palette(int index, const CustomPalette &palette, bool save = true);

// HSV <-> RGB conversion utilities (h: 0..360, s: 0..100, v: 0..100)
uint32_t hsv_to_rgb_hex(int h, int s, int v);
void rgb_hex_to_hsv(uint32_t hex_rgb, int &h, int &s, int &v);

// GitHub auto-updater configuration & skipped tag persistence
std::string update_repo_slug();
void set_update_repo_slug(const std::string &slug, bool save = true);
std::string update_skip_tag();
void set_update_skip_tag(const std::string &tag, bool save = true);

// App Text Color override setting (0 = Theme Default, 1..15 = Presets, 16 = Custom Wheel Text Color)
int text_color_count();
int text_color_index();
const char *text_color_name(int index);
Color text_color_preview(int index);
void set_text_color_index(int index, bool save = true);
void step_text_color(int delta);
uint32_t custom_text_color_rgb();
void set_custom_text_color_rgb(uint32_t hex_rgb, bool save = true);

struct DisplayResolution {
	const char *label;      // e.g. "1280x720 (16:9 HD 720p)"
	const char *aspect_tag; // e.g. "16:9", "4:3", "16:10", "5:4", "21:9"
	int width;
	int height;
	float aspect;     // target aspect ratio (width / height)
	float safe_scale; // viewport scale (1.0 = full, <1.0 = overscan safe)
	float ui_factor;  // UI element scale adjustment to keep layout aligned
};

int display_resolution_count();
int display_resolution_index();
const DisplayResolution &display_resolution(int index);
const DisplayResolution &current_display_resolution();
void set_display_resolution(int index, bool save = true);
float display_aspect_ratio();
void display_viewport_box(float canvas_w, float canvas_h, float &vx, float &vy, float &vw, float &vh);

constexpr float DEFAULT_UI_SCALE = 1.15f;
constexpr int UI_SCALE_MIN_PCT = 70;
constexpr int UI_SCALE_MAX_PCT = 105;
constexpr int UI_SCALE_STEP_PCT = 5;

constexpr int HOME_SCALE_MIN_PCT = 70;
constexpr int HOME_SCALE_MAX_PCT = 105;
constexpr int HOME_SCALE_STEP_PCT = 5;

float ui_scale();
int ui_scale_percent();
void set_ui_scale_percent(int pct, bool save = true);

float home_scale();
int home_scale_percent();
void set_home_scale_percent(int pct, bool save = true);

void load_ui_scale();

inline float S(float v) { return v * ui_scale(); }
inline float HS(float v) { return v * home_scale(); }

struct ScaledFloat {
	float base;
	operator float() const { return base * ui_scale(); }
};

struct ScaledInt {
	int base;
	operator int() const { return (int)(base * ui_scale() + 0.5f); }
	float operator*(float k) const { return (int)(*this) * k; }
};

inline const ScaledFloat UI_SCALE{ 1.0f };

// Typography (1920x1080 canvas)
inline const ScaledInt SIZE_PAGE_HEADER{ 48 };    // Bold
inline const ScaledInt SIZE_SECTION_HEADER{ 32 }; // Semi-Bold
inline const ScaledInt SIZE_CARD_TITLE{ 24 };     // Medium
inline const ScaledInt SIZE_BODY{ 20 };           // Regular
inline const ScaledInt SIZE_SMALL{ 16 };          // Regular: kbd hints, details
inline const ScaledInt SIZE_SUBTITLE{ 42 };       // Semi-Bold: video subtitles

// Rounded geometry
inline const ScaledFloat RADIUS_FIELD{ 14.0f };    // cards, buttons, keys, list rows
inline const ScaledFloat RADIUS_BOX{ 26.0f };      // large panels
inline const ScaledFloat RADIUS_SELECTOR{ 99.0f }; // pills & capsules
inline const ScaledFloat FOCUS_RING{ 3.5f };

// Focus motion
constexpr float FOCUS_SCALE = 1.08f;
constexpr float FOCUS_DURATION = 0.14f;
constexpr float ALPHA_UNFOCUSED = 0.6f;

// Autoplay next video popup duration (3s - 60s, default 15s)
constexpr int NEXT_POPUP_MIN_SEC = 3;
constexpr int NEXT_POPUP_MAX_SEC = 60;
constexpr int DEFAULT_NEXT_POPUP_SEC = 15;
int next_video_popup_duration();
void set_next_video_popup_duration(int seconds, bool save = true);
void step_next_video_popup_duration(int delta);

// Subtitle customization
int subtitle_size_count();
int subtitle_size_index();
const char *subtitle_size_name(int index);
float subtitle_size_multiplier();
int subtitle_pixel_size();
void set_subtitle_size_index(int index, bool save = true);
void step_subtitle_size(int delta);

int subtitle_color_count();
int subtitle_color_index();
const char *subtitle_color_name(int index);
Color subtitle_color();
void set_subtitle_color_index(int index, bool save = true);
void step_subtitle_color(int delta);

int subtitle_style_count();
int subtitle_style_index();
const char *subtitle_style_name(int index);
void set_subtitle_style_index(int index, bool save = true);
void step_subtitle_style(int delta);

float subtitle_delay_seconds();
void set_subtitle_delay_seconds(float sec, bool save = true);
void step_subtitle_delay(float delta);

int subtitle_bg_opacity_pct();
void set_subtitle_bg_opacity_pct(int pct, bool save = true);
void step_subtitle_bg_opacity(int delta);

int subtitle_vertical_offset_pct();
void set_subtitle_vertical_offset_pct(int pct, bool save = true);
void step_subtitle_vertical_offset(int delta);

// Details page layout mode
bool details_layout_android_tv();
void set_details_layout_android_tv(bool android_tv, bool save = true);
void toggle_details_layout();

// Anti-spoiler toggle
bool blur_unwatched_episodes();
void set_blur_unwatched_episodes(bool blur, bool save = true);
void toggle_blur_unwatched_episodes();

// Persistent disk image cache limit in MB
int image_cache_limit_mb();
void set_image_cache_limit_mb(int mb, bool save = true);
void step_image_cache_limit(int delta);

// Online wallpaper screensaver + idle sleep timer
bool screensaver_enabled();
void set_screensaver_enabled(bool enabled, bool save = true);
void toggle_screensaver_enabled();
int wallpaper_refresh_interval_days();
void set_wallpaper_refresh_interval_days(int days, bool save = true);
void step_wallpaper_refresh_interval(int direction);

int idle_screensaver_minutes();
void set_idle_screensaver_minutes(int minutes, bool save = true);
void step_idle_screensaver_minutes(int delta);

int screensaver_switch_seconds();
void set_screensaver_switch_seconds(int seconds, bool save = true);
void step_screensaver_switch_seconds(int delta);

int screensaver_brightness_pct();
void set_screensaver_brightness_pct(int pct, bool save = true);
void step_screensaver_brightness_pct(int delta);

// "Are You Still Watching?" check after N consecutive episodes
bool still_watching_enabled();
void set_still_watching_enabled(bool enabled, bool save = true);
void toggle_still_watching_enabled();

int still_watching_episodes();
void set_still_watching_episodes(int count, bool save = true);
void step_still_watching_episodes(int delta);

int still_watching_timeout_sec();
void set_still_watching_timeout_sec(int seconds, bool save = true);
void step_still_watching_timeout_sec(int delta);

// App & Screensaver Clock display
bool clock_enabled();
void set_clock_enabled(bool enabled, bool save = true);
void toggle_clock_enabled();

bool clock_24h_format();
void set_clock_24h_format(bool is_24h, bool save = true);
void toggle_clock_24h_format();

int clock_offset_hours();
void set_clock_offset_hours(int hours, bool save = true);
void step_clock_offset_hours(int delta);

int clock_offset_minutes();
void set_clock_offset_minutes(int minutes, bool save = true);
void step_clock_offset_minutes(int delta);

std::string format_clock_time();

} // namespace theme
