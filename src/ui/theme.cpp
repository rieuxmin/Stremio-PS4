#include "theme.h"

#include "../core/color_contrast.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#ifndef STREMIO_GITHUB_REPO
#define STREMIO_GITHUB_REPO "rieuxmin/Stremio-PS4"
#endif

namespace theme {

Color BASE_100 = rgb(0x070B14);
Color BASE_200 = rgb(0x111A2B);
Color BASE_300 = rgb(0x1F2D47);
Color BASE_CONTENT = rgb(0xF2F6FC);
Color BASE_CONTENT_MUTED = rgb(0xF2F6FC, 0.65f);

Color PRIMARY = rgb(0x0A84FF);
Color PRIMARY_CONTENT = rgb(0xFFFFFF);
Color SECONDARY = rgb(0x5E5CE6);
Color SECONDARY_CONTENT = rgb(0xFFFFFF);
Color ACCENT = rgb(0x32D7D2);
Color ACCENT_CONTENT = rgb(0x090D14);
Color WARNING = rgb(0xFBBF24);
Color WARNING_CONTENT = rgb(0x090D14);
Color ERROR = rgb(0xFF453A);
Color ERROR_CONTENT = rgb(0x090D14);

namespace {
const char *UI_SCALE_CFG = "ui_scale.cfg";
int g_ui_scale_pct = 100;
int g_home_scale_pct = 100;
int g_color_scheme = 0;
bool g_custom_palette_active = false;
CustomPalette g_custom_palette{};
int g_display_res = 0;
int g_next_popup_sec = DEFAULT_NEXT_POPUP_SEC;
int g_sub_size = 1;
int g_sub_color = 0;
int g_sub_style = 0;
float g_sub_delay = 0.0f;
int g_sub_bg_opacity_pct = 75;
int g_sub_v_offset_pct = 5;
int g_details_android_tv = 1;
int g_blur_unwatched = 0;
int g_img_cache_mb = 500;
int g_screensaver_enabled = 1;
int g_wallpaper_refresh_days = 7;
int g_idle_screensaver_min = 5;
int g_screensaver_switch_sec = 20;
int g_screensaver_bright_pct = 75;
int g_still_watching_enabled = 1;
int g_still_watching_eps = 4;
int g_still_watching_timeout = 60;
int g_clock_enabled = 1;
int g_clock_24h = 0;
int g_clock_offset_hours = 0;
int g_clock_offset_mins = 0;
int g_text_color_idx = 0;
uint32_t g_custom_text_rgb = 0x32D7D2;

std::string g_update_repo_slug = STREMIO_GITHUB_REPO;
std::string g_update_skip_tag;

const DisplayResolution DISPLAY_RESOLUTIONS[] = {
	{ "1920x1080 (16:9 Full HD - Default)", "16:9",  1920, 1080, 16.0f / 9.0f,  1.00f, 1.00f },
	{ "1920x1080 (16:9 TV Overscan 95%)",   "16:9",  1920, 1080, 16.0f / 9.0f,  0.95f, 0.98f },
	{ "1920x1080 (16:9 TV Overscan 90%)",   "16:9",  1920, 1080, 16.0f / 9.0f,  0.90f, 0.95f },
	{ "1600x900 (16:9 HD+)",                "16:9",  1600,  900, 16.0f / 9.0f,  0.96f, 0.95f },
	{ "1366x768 (16:9 WXGA TV)",            "16:9",  1366,  768, 16.0f / 9.0f,  0.95f, 0.92f },
	{ "1280x720 (16:9 HD 720p)",            "16:9",  1280,  720, 16.0f / 9.0f,  1.00f, 0.92f },
	{ "1280x720 (16:9 720p Overscan Safe)", "16:9",  1280,  720, 16.0f / 9.0f,  0.92f, 0.90f },
	{ "1024x576 (16:9 PAL Widescreen)",     "16:9",  1024,  576, 16.0f / 9.0f,  0.94f, 0.88f },
	{ "960x540 (16:9 qHD)",                 "16:9",   960,  540, 16.0f / 9.0f,  0.94f, 0.88f },
	{ "1680x1050 (16:10 WSXGA+)",           "16:10", 1680, 1050, 16.0f / 10.0f, 1.00f, 0.95f },
	{ "1440x900 (16:10 WXGA+)",             "16:10", 1440,  900, 16.0f / 10.0f, 1.00f, 0.92f },
	{ "1280x800 (16:10 WXGA)",              "16:10", 1280,  800, 16.0f / 10.0f, 1.00f, 0.90f },
	{ "1440x1080 (4:3 HD Pillarbox)",       "4:3",   1440, 1080,  4.0f / 3.0f,  1.00f, 0.88f },
	{ "1280x960 (4:3 SXGA-)",               "4:3",   1280,  960,  4.0f / 3.0f,  0.96f, 0.86f },
	{ "1024x768 (4:3 XGA)",                 "4:3",   1024,  768,  4.0f / 3.0f,  0.95f, 0.85f },
	{ "800x600 (4:3 SVGA)",                 "4:3",    800,  600,  4.0f / 3.0f,  0.93f, 0.84f },
	{ "640x480 (4:3 VGA / 480p SDTV)",      "4:3",    640,  480,  4.0f / 3.0f,  0.91f, 0.82f },
	{ "1280x1024 (5:4 SXGA)",               "5:4",   1280, 1024,  5.0f / 4.0f,  1.00f, 0.85f },
	{ "2560x1080 (21:9 Ultrawide)",         "21:9",  2560, 1080, 21.0f / 9.0f,  1.00f, 0.94f },
};
const int DISPLAY_RES_COUNT = (int)(sizeof(DISPLAY_RESOLUTIONS) / sizeof(DISPLAY_RESOLUTIONS[0]));

struct SchemeDef {
	const char *name;
	const char *tagline;
	uint32_t base_100, base_200, base_300, base_content;
	uint32_t primary, secondary, accent, warning, error;
};

// Ten distinct preset color palettes.
const SchemeDef PREBUILT_SCHEMES[PREBUILT_SCHEME_COUNT] = {
	{ "Moon Jelly",       "Deep-sea neon",
	  0x080D1C, 0x111C33, 0x223653, 0xF4F8FF, 0x4F8CFF, 0x9B71FF, 0x55E6D0, 0xFFD166, 0xFF5C7A },
	{ "Moss Arcade",      "Pixel garden",
	  0x09140F, 0x15251B, 0x2A4030, 0xF2FFF4, 0x7CE38B, 0x4FC3A1, 0xE4C95B, 0xFFB86B, 0xFF6B6B },
	{ "Peach Comet",      "Warm orbit",
	  0x1A0D12, 0x2B1720, 0x4B2930, 0xFFF4F1, 0xFF8066, 0xFFB35C, 0xD98CFF, 0xFFDA76, 0xFF4F69 },
	{ "Arctic Soda",      "Glacier pop",
	  0x07151C, 0x102832, 0x1C414B, 0xF0FCFF, 0x43D9E8, 0x54A9FF, 0xB5F36D, 0xFFD36E, 0xFF7185 },
	{ "Velvet Meteor",    "Plum after-dark",
	  0x120A1D, 0x211432, 0x39234F, 0xFAF3FF, 0xC477FF, 0x8B7CFF, 0xFF76B7, 0xF6C85F, 0xFF637D },
	{ "Cactus Radio",     "Desert signal",
	  0x171107, 0x29200D, 0x463515, 0xFFF9E8, 0xE7B84B, 0xF28E4B, 0x67D6A4, 0xF5D76E, 0xF45B69 },
	{ "Blueberry Static", "Electric dusk",
	  0x0B0B1C, 0x17172D, 0x2A2B4A, 0xF3F4FF, 0x8585FF, 0x4DC2FF, 0xFF79C6, 0xF4D35E, 0xFF5A5F },
	{ "Magma Moth",       "Volcanic glow",
	  0x180C08, 0x2B1710, 0x49271A, 0xFFF5EE, 0xFF7547, 0xFFB547, 0x8DE0A1, 0xFFE17A, 0xF4485E },
	{ "Mint UFO",         "Cosmic mint",
	  0x071714, 0x102B26, 0x1C4840, 0xEEFFF9, 0x54D6A7, 0x45B9C9, 0xE1A5FF, 0xF6D365, 0xFF6384 },
	{ "Pink Nebula",      "Candy cosmos",
	  0x180B18, 0x2B142B, 0x472249, 0xFFF2FF, 0xF26BCB, 0xA98BFF, 0xF4A261, 0xFFEAA1, 0xFF5D73 },
};

const int TOTAL_SCHEME_COUNT = PREBUILT_SCHEME_COUNT;

const struct { const char *name; uint32_t hex; } TEXT_COLOR_PRESETS[] = {
	{ "Theme Default",         0x000000 },
	{ "Crisp Pure White",      0xFFFFFF },
	{ "Soft Ice White",        0xEEF4F8 },
	{ "Warm Ivory Cream",      0xFFF8E7 },
	{ "Cinema Yellow",         0xFFEB3B },
	{ "Amber Gold",            0xFFD54F },
	{ "Electric Cyan",         0x00E5FF },
	{ "Sky Blue",              0x7DD3FC },
	{ "Mint Emerald",          0x6EE7B7 },
	{ "Matrix Neon Green",     0x00FF66 },
	{ "Lavender Mist",         0xE9D5FF },
	{ "Neon Magenta Pink",     0xF472B6 },
	{ "Coral Rose",            0xFDA4AF },
	{ "Sunset Peach",          0xFDBA74 },
	{ "Silver Chrome",         0xD4D4D8 },
	{ "Soft Slate Grey",       0x94A3B8 },
	{ "Custom Wheel Color",    0x32D7D2 },
};
const int TEXT_COLOR_PRESET_COUNT = (int)(sizeof(TEXT_COLOR_PRESETS) / sizeof(TEXT_COLOR_PRESETS[0]));

uint32_t auto_contrast_content(uint32_t bg_hex) {
	return color_contrast::best_text(bg_hex);
}

uint32_t theme_content(uint32_t preferred, const SchemeDef &s) {
	if (color_contrast::ratio(preferred, s.base_100) >= 4.5 &&
			color_contrast::ratio(preferred, s.base_200) >= 4.5 &&
			color_contrast::ratio(preferred, s.base_300) >= 4.5) {
		return preferred;
	}
	const double white = std::min({ color_contrast::ratio(0xFFFFFF, s.base_100),
			color_contrast::ratio(0xFFFFFF, s.base_200), color_contrast::ratio(0xFFFFFF, s.base_300) });
	const double dark = std::min({ color_contrast::ratio(0x090D14, s.base_100),
			color_contrast::ratio(0x090D14, s.base_200), color_contrast::ratio(0x090D14, s.base_300) });
	return white >= dark ? 0xFFFFFF : 0x090D14;
}

const SchemeDef &scheme_def(int index) {
	if (index < 0 || index >= PREBUILT_SCHEME_COUNT) return PREBUILT_SCHEMES[0];
	return PREBUILT_SCHEMES[index];
}

SchemeDef palette_scheme(int index, const CustomPalette &p) {
	SchemeDef s = scheme_def(index);
	s.base_100 = p.background;
	s.base_200 = p.surface;
	s.base_300 = p.elevated;
	s.primary = p.primary;
	s.secondary = p.secondary;
	s.accent = p.accent;
	s.warning = p.warning;
	s.error = p.error;
	return s;
}

std::string hex6(uint32_t v) {
	char buf[16];
	snprintf(buf, sizeof(buf), "%06X", v & 0xFFFFFFu);
	return buf;
}

uint32_t parse_hex6(const char *s) {
	return (uint32_t)strtoul(s, nullptr, 16) & 0xFFFFFFu;
}

// Line-safe key lookup ("key=value\n") so prefix substrings never collide.
std::string find_cfg_value(const std::string &cfg, const std::string &key) {
	const std::string prefix = key + "=";
	size_t pos = 0;
	while (pos < cfg.size()) {
		size_t nl = cfg.find('\n', pos);
		if (nl == std::string::npos) nl = cfg.size();
		if (nl - pos >= prefix.size() && cfg.compare(pos, prefix.size(), prefix) == 0) {
			std::string val = cfg.substr(pos + prefix.size(), nl - (pos + prefix.size()));
			while (!val.empty() && (val.back() == '\r' || val.back() == ' ')) val.pop_back();
			return val;
		}
		pos = nl + 1;
	}
	return "";
}

void apply_active_colors() {
	const SchemeDef s = g_custom_palette_active
			? palette_scheme(g_color_scheme, g_custom_palette) : scheme_def(g_color_scheme);
	BASE_100 = rgb(s.base_100);
	BASE_200 = rgb(s.base_200);
	BASE_300 = rgb(s.base_300);

	uint32_t content_hex = s.base_content;
	if (g_text_color_idx > 0 && g_text_color_idx < TEXT_COLOR_PRESET_COUNT) {
		if (g_text_color_idx == TEXT_COLOR_PRESET_COUNT - 1) {
			content_hex = g_custom_text_rgb;
		} else {
			content_hex = TEXT_COLOR_PRESETS[g_text_color_idx].hex;
		}
	}
	BASE_CONTENT = rgb(theme_content(content_hex, s));
	BASE_CONTENT_MUTED = g_custom_palette_active ? BASE_CONTENT.with_alpha(0.75f) : rgb(0xCBD5E1);
	PRIMARY = rgb(s.primary);
	PRIMARY_CONTENT = rgb(auto_contrast_content(s.primary));
	SECONDARY = rgb(s.secondary);
	SECONDARY_CONTENT = rgb(auto_contrast_content(s.secondary));
	ACCENT = rgb(s.accent);
	ACCENT_CONTENT = rgb(auto_contrast_content(s.accent));
	WARNING = rgb(s.warning);
	WARNING_CONTENT = rgb(auto_contrast_content(s.warning));
	ERROR = rgb(s.error);
	ERROR_CONTENT = rgb(auto_contrast_content(s.error));
}

bool save_ui_cfg() {
	const std::string path = platform::data_dir() + UI_SCALE_CFG;
	std::string out = "scale=" + std::to_string(g_ui_scale_pct) +
			"\nhome_scale=" + std::to_string(g_home_scale_pct) +
			"\nscheme=" + std::to_string(g_color_scheme) +
			"\ncustom_theme=" + std::to_string(g_custom_palette_active ? 1 : 0) +
			"\ntheme_background=" + hex6(g_custom_palette.background) +
			"\ntheme_surface=" + hex6(g_custom_palette.surface) +
			"\ntheme_elevated=" + hex6(g_custom_palette.elevated) +
			"\ntheme_primary=" + hex6(g_custom_palette.primary) +
			"\ntheme_secondary=" + hex6(g_custom_palette.secondary) +
			"\ntheme_accent=" + hex6(g_custom_palette.accent) +
			"\ntheme_warning=" + hex6(g_custom_palette.warning) +
			"\ntheme_error=" + hex6(g_custom_palette.error) +
			"\ndisplay=" + std::to_string(g_display_res) +
			"\npopup_sec=" + std::to_string(g_next_popup_sec) +
			"\nsub_size=" + std::to_string(g_sub_size) +
			"\nsub_color=" + std::to_string(g_sub_color) +
			"\nsub_style=" + std::to_string(g_sub_style) +
			"\nsub_delay=" + std::to_string(g_sub_delay) +
			"\nsub_bg_opacity=" + std::to_string(g_sub_bg_opacity_pct) +
			"\nsub_v_offset=" + std::to_string(g_sub_v_offset_pct) +
			"\ndetails_layout=" + std::to_string(g_details_android_tv) +
			"\nblur_unwatched=" + std::to_string(g_blur_unwatched) +
			"\nimg_cache_mb_v2=" + std::to_string(g_img_cache_mb) +
			"\nscreensaver_on=" + std::to_string(g_screensaver_enabled) +
			"\nwallpaper_refresh_days=" + std::to_string(g_wallpaper_refresh_days) +
			"\nidle_sleep_min=" + std::to_string(g_idle_screensaver_min) +
			"\nss_switch_sec=" + std::to_string(g_screensaver_switch_sec) +
			"\nss_bright_pct_v2=" + std::to_string(g_screensaver_bright_pct) +
			"\nstill_watch_on=" + std::to_string(g_still_watching_enabled) +
			"\nstill_watch_eps=" + std::to_string(g_still_watching_eps) +
			"\nstill_watch_sec=" + std::to_string(g_still_watching_timeout) +
			"\nclock_on=" + std::to_string(g_clock_enabled) +
			"\nclock_24h=" + std::to_string(g_clock_24h) +
			"\nclock_offset_hr=" + std::to_string(g_clock_offset_hours) +
			"\nclock_offset_min=" + std::to_string(g_clock_offset_mins) +
			"\ntext_color=" + std::to_string(g_text_color_idx) +
			"\ncustom_text_rgb=" + hex6(g_custom_text_rgb) +
			"\nupdate_repo=" + g_update_repo_slug +
			"\nupdate_skip_tag=" + g_update_skip_tag + "\n";
	if (platform::write_file(path, out)) return true;
	platform::log("theme: could not save appearance settings");
	return false;
}
} // namespace

int display_resolution_count() {
	return DISPLAY_RES_COUNT;
}

int display_resolution_index() {
	return g_display_res;
}

const DisplayResolution &display_resolution(int index) {
	if (index < 0 || index >= DISPLAY_RES_COUNT) return DISPLAY_RESOLUTIONS[0];
	return DISPLAY_RESOLUTIONS[index];
}

const DisplayResolution &current_display_resolution() {
	return display_resolution(g_display_res);
}

void set_display_resolution(int index, bool save) {
	if (index < 0) index = (index % DISPLAY_RES_COUNT + DISPLAY_RES_COUNT) % DISPLAY_RES_COUNT;
	else index = index % DISPLAY_RES_COUNT;
	g_display_res = index;
	if (save) save_ui_cfg();
}

float display_aspect_ratio() {
	return current_display_resolution().aspect;
}

void display_viewport_box(float canvas_w, float canvas_h, float &vx, float &vy, float &vw, float &vh) {
	const DisplayResolution &d = current_display_resolution();
	const float canvas_aspect = canvas_w / canvas_h;
	if (d.aspect <= canvas_aspect) {
		vh = canvas_h * d.safe_scale;
		vw = vh * d.aspect;
	} else {
		vw = canvas_w * d.safe_scale;
		vh = vw / d.aspect;
	}
	vx = (canvas_w - vw) * 0.5f;
	vy = (canvas_h - vh) * 0.5f;
}

int color_scheme_count() {
	return TOTAL_SCHEME_COUNT;
}

int color_scheme_index() {
	return g_color_scheme;
}

const char *color_scheme_name(int index) {
	return scheme_def(index).name;
}

const char *color_scheme_tagline(int index) {
	return scheme_def(index).tagline;
}

SchemePreview palette_preview(int index, const CustomPalette &palette) {
	const SchemeDef s = palette_scheme(index, palette);
	uint32_t content_hex = s.base_content;
	if (g_text_color_idx > 0 && g_text_color_idx < TEXT_COLOR_PRESET_COUNT) {
		content_hex = (g_text_color_idx == TEXT_COLOR_PRESET_COUNT - 1)
				? g_custom_text_rgb
				: TEXT_COLOR_PRESETS[g_text_color_idx].hex;
	}
	content_hex = theme_content(content_hex, s);
	return SchemePreview{
		s.name,
		s.tagline,
		rgb(s.base_100), rgb(s.base_200), rgb(s.base_300), rgb(content_hex),
		rgb(s.primary), rgb(auto_contrast_content(s.primary)),
		rgb(s.secondary), rgb(auto_contrast_content(s.secondary)),
		rgb(s.accent), rgb(auto_contrast_content(s.accent))
	};
}

CustomPalette palette_for_scheme(int index) {
	const SchemeDef &s = scheme_def(index);
	return { s.base_100, s.base_200, s.base_300, s.primary, s.secondary, s.accent, s.warning, s.error };
}

CustomPalette active_palette() {
	return g_custom_palette_active ? g_custom_palette : palette_for_scheme(g_color_scheme);
}

bool custom_palette_active() {
	return g_custom_palette_active;
}

bool palette_is_readable(const CustomPalette &p) {
	const uint32_t backgrounds[] = { p.background, p.surface, p.elevated };
	const uint32_t controls[] = { p.primary, p.secondary, p.accent, p.warning, p.error };
	for (uint32_t control : controls) {
		if (color_contrast::ratio(auto_contrast_content(control), control) < 4.5) return false;
	}
	double white = 21.0;
	for (uint32_t background : backgrounds) {
		white = std::min(white, color_contrast::ratio(0xFFFFFF, background));
		for (uint32_t focus : controls) {
			if (color_contrast::ratio(focus, background) < 3.0) return false;
		}
	}
	return white >= 4.5;
}

SchemePreview color_scheme_preview(int index) {
	return palette_preview(index, palette_for_scheme(index));
}

bool apply_palette(int index, const CustomPalette &palette, bool save) {
	if (index < 0 || index >= TOTAL_SCHEME_COUNT || !palette_is_readable(palette)) return false;
	const int old_scheme = g_color_scheme;
	const CustomPalette old_palette = g_custom_palette;
	const bool old_custom = g_custom_palette_active;
	g_color_scheme = index;
	g_custom_palette = palette;
	g_custom_palette_active = true;
	apply_active_colors();
	if (save && !save_ui_cfg()) {
		g_color_scheme = old_scheme;
		g_custom_palette = old_palette;
		g_custom_palette_active = old_custom;
		apply_active_colors();
		return false;
	}
	return true;
}

void set_color_scheme(int index, bool save) {
	if (index < 0) index = (index % TOTAL_SCHEME_COUNT + TOTAL_SCHEME_COUNT) % TOTAL_SCHEME_COUNT;
	else index = index % TOTAL_SCHEME_COUNT;
	g_color_scheme = index;
	g_custom_palette_active = false;
	apply_active_colors();
	if (save) save_ui_cfg();
}

uint32_t hsv_to_rgb_hex(int h, int s, int v) {
	h = ((h % 360) + 360) % 360;
	s = std::clamp(s, 0, 100);
	v = std::clamp(v, 0, 100);
	const float hf = h / 60.0f;
	const float sf = s / 100.0f;
	const float vf = v / 100.0f;
	const int i = (int)std::floor(hf) % 6;
	const float f = hf - std::floor(hf);
	const float p = vf * (1.0f - sf);
	const float q = vf * (1.0f - f * sf);
	const float t = vf * (1.0f - (1.0f - f) * sf);
	float r = 0, g = 0, b = 0;
	switch (i) {
		case 0: r = vf; g = t;  b = p;  break;
		case 1: r = q;  g = vf; b = p;  break;
		case 2: r = p;  g = vf; b = t;  break;
		case 3: r = p;  g = q;  b = vf; break;
		case 4: r = t;  g = p;  b = vf; break;
		default:r = vf; g = p;  b = q;  break;
	}
	const uint32_t ri = (uint32_t)std::clamp((int)(r * 255.0f + 0.5f), 0, 255);
	const uint32_t gi = (uint32_t)std::clamp((int)(g * 255.0f + 0.5f), 0, 255);
	const uint32_t bi = (uint32_t)std::clamp((int)(b * 255.0f + 0.5f), 0, 255);
	return (ri << 16) | (gi << 8) | bi;
}

void rgb_hex_to_hsv(uint32_t hex_rgb, int &h, int &s, int &v) {
	const float r = ((hex_rgb >> 16) & 0xFF) / 255.0f;
	const float g = ((hex_rgb >> 8) & 0xFF) / 255.0f;
	const float b = (hex_rgb & 0xFF) / 255.0f;
	const float cmax = std::max({ r, g, b });
	const float cmin = std::min({ r, g, b });
	const float diff = cmax - cmin;
	float hf = 0.0f;
	if (diff > 0.0001f) {
		if (cmax == r) hf = 60.0f * std::fmod((g - b) / diff, 6.0f);
		else if (cmax == g) hf = 60.0f * ((b - r) / diff + 2.0f);
		else hf = 60.0f * ((r - g) / diff + 4.0f);
	}
	if (hf < 0.0f) hf += 360.0f;
	const float sf = (cmax <= 0.0001f) ? 0.0f : (diff / cmax);
	h = ((int)std::round(hf)) % 360;
	s = std::clamp((int)std::round(sf * 100.0f), 0, 100);
	v = std::clamp((int)std::round(cmax * 100.0f), 0, 100);
}

std::string update_repo_slug() {
	return g_update_repo_slug;
}

void set_update_repo_slug(const std::string &slug, bool save) {
	if (!slug.empty()) g_update_repo_slug = slug;
	if (save) save_ui_cfg();
}

std::string update_skip_tag() {
	return g_update_skip_tag;
}

void set_update_skip_tag(const std::string &tag, bool save) {
	g_update_skip_tag = tag;
	if (save) save_ui_cfg();
}

int text_color_count() {
	return TEXT_COLOR_PRESET_COUNT;
}

int text_color_index() {
	return g_text_color_idx;
}

const char *text_color_name(int index) {
	if (index < 0 || index >= TEXT_COLOR_PRESET_COUNT) return TEXT_COLOR_PRESETS[0].name;
	return TEXT_COLOR_PRESETS[index].name;
}

Color text_color_preview(int index) {
	if (index <= 0 || index >= TEXT_COLOR_PRESET_COUNT) {
		return rgb(scheme_def(g_color_scheme).base_content);
	}
	if (index == TEXT_COLOR_PRESET_COUNT - 1) {
		return rgb(g_custom_text_rgb);
	}
	return rgb(TEXT_COLOR_PRESETS[index].hex);
}

void set_text_color_index(int index, bool save) {
	if (index < 0) index = (index % TEXT_COLOR_PRESET_COUNT + TEXT_COLOR_PRESET_COUNT) % TEXT_COLOR_PRESET_COUNT;
	else index = index % TEXT_COLOR_PRESET_COUNT;
	g_text_color_idx = index;
	apply_active_colors();
	if (save) save_ui_cfg();
}

void step_text_color(int delta) {
	set_text_color_index((g_text_color_idx + delta + TEXT_COLOR_PRESET_COUNT) % TEXT_COLOR_PRESET_COUNT, true);
}

uint32_t custom_text_color_rgb() {
	return g_custom_text_rgb;
}

void set_custom_text_color_rgb(uint32_t hex_rgb, bool save) {
	g_custom_text_rgb = hex_rgb & 0xFFFFFFu;
	g_text_color_idx = TEXT_COLOR_PRESET_COUNT - 1;
	apply_active_colors();
	if (save) save_ui_cfg();
}

int ui_scale_percent() {
	return g_ui_scale_pct;
}

float ui_scale() {
	return DEFAULT_UI_SCALE * (g_ui_scale_pct / 100.0f) * current_display_resolution().ui_factor;
}

void set_ui_scale_percent(int pct, bool save) {
	pct = std::clamp(pct, UI_SCALE_MIN_PCT, UI_SCALE_MAX_PCT);
	pct = ((pct + UI_SCALE_STEP_PCT / 2) / UI_SCALE_STEP_PCT) * UI_SCALE_STEP_PCT;
	g_ui_scale_pct = std::clamp(pct, UI_SCALE_MIN_PCT, UI_SCALE_MAX_PCT);
	if (save) save_ui_cfg();
}

int home_scale_percent() {
	return g_home_scale_pct;
}

float home_scale() {
	return DEFAULT_UI_SCALE * (g_home_scale_pct / 100.0f) * current_display_resolution().ui_factor;
}

void set_home_scale_percent(int pct, bool save) {
	pct = std::clamp(pct, HOME_SCALE_MIN_PCT, HOME_SCALE_MAX_PCT);
	pct = ((pct + HOME_SCALE_STEP_PCT / 2) / HOME_SCALE_STEP_PCT) * HOME_SCALE_STEP_PCT;
	g_home_scale_pct = std::clamp(pct, HOME_SCALE_MIN_PCT, HOME_SCALE_MAX_PCT);
	if (save) save_ui_cfg();
}

void load_ui_scale() {
	set_color_scheme(0, false);
	set_display_resolution(0, false);
	std::string cfg;
	if (!platform::read_file(platform::data_dir() + UI_SCALE_CFG, cfg)) return;

	auto read_int = [&](const char *k, int &dst, int lo, int hi) {
		const std::string v = find_cfg_value(cfg, k);
		if (!v.empty()) {
			const int val = atoi(v.c_str());
			if (val >= lo && val <= hi) dst = val;
		}
	};

	read_int("text_color", g_text_color_idx, 0, TEXT_COLOR_PRESET_COUNT - 1);
	{
		const std::string v = find_cfg_value(cfg, "custom_text_rgb");
		if (!v.empty()) g_custom_text_rgb = parse_hex6(v.c_str());
	}
	{
		const std::string v = find_cfg_value(cfg, "scale");
		if (!v.empty()) {
			const int pct = atoi(v.c_str());
			if (pct >= 65 && pct <= 125) set_ui_scale_percent(pct, false);
		}
	}
	{
		const std::string v = find_cfg_value(cfg, "home_scale");
		if (!v.empty()) {
			const int hpct = atoi(v.c_str());
			if (hpct >= 50 && hpct <= 130) set_home_scale_percent(hpct, false);
		}
	}
	{
		const std::string v = find_cfg_value(cfg, "scheme");
		if (!v.empty()) {
			const int scheme = atoi(v.c_str());
			set_color_scheme((scheme >= 0 && scheme < TOTAL_SCHEME_COUNT) ? scheme : 0, false);
		}
	}
	if (find_cfg_value(cfg, "custom_theme") == "1") {
		CustomPalette p{};
		const char *keys[] = { "theme_background", "theme_surface", "theme_elevated", "theme_primary",
				"theme_secondary", "theme_accent", "theme_warning", "theme_error" };
		uint32_t *values[] = { &p.background, &p.surface, &p.elevated, &p.primary,
				&p.secondary, &p.accent, &p.warning, &p.error };
		bool valid = true;
		for (int i = 0; i < 8; ++i) {
			const std::string value = find_cfg_value(cfg, keys[i]);
			if (value.size() != 6 || !std::all_of(value.begin(), value.end(), [](unsigned char c) {
						return std::isxdigit(c) != 0;
					})) {
				valid = false;
				break;
			}
			*values[i] = parse_hex6(value.c_str());
		}
		if (!valid || !apply_palette(g_color_scheme, p, false))
			platform::log("theme: saved custom palette is invalid or unreadable; using preset");
	}
	apply_active_colors();

	{
		const std::string v = find_cfg_value(cfg, "display");
		if (!v.empty()) {
			const int disp = atoi(v.c_str());
			if (disp >= 0 && disp < DISPLAY_RES_COUNT) set_display_resolution(disp, false);
		}
	}
	read_int("popup_sec", g_next_popup_sec, NEXT_POPUP_MIN_SEC, NEXT_POPUP_MAX_SEC);
	read_int("sub_size", g_sub_size, 0, subtitle_size_count() - 1);
	read_int("sub_color", g_sub_color, 0, subtitle_color_count() - 1);
	read_int("sub_style", g_sub_style, 0, subtitle_style_count() - 1);
	{
		const std::string v = find_cfg_value(cfg, "sub_delay");
		if (!v.empty()) {
			const float sdel = (float)atof(v.c_str());
			if (sdel >= -10.0f && sdel <= 10.0f) g_sub_delay = sdel;
		}
	}
	read_int("sub_bg_opacity", g_sub_bg_opacity_pct, 0, 100);
	read_int("sub_v_offset", g_sub_v_offset_pct, 0, 30);
	read_int("details_layout", g_details_android_tv, 0, 1);
	read_int("blur_unwatched", g_blur_unwatched, 0, 1);
	{
		const std::string v = find_cfg_value(cfg, "img_cache_mb_v2");
		if (!v.empty()) {
			const int mb = atoi(v.c_str());
			if (mb == 0 || mb == 100 || mb == 250 || mb == 500) g_img_cache_mb = mb;
		}
	}
	read_int("screensaver_on", g_screensaver_enabled, 0, 1);
	{
		const std::string v = find_cfg_value(cfg, "wallpaper_refresh_days");
		if (!v.empty()) {
			const int days = atoi(v.c_str());
			if (days == 1 || days == 7) g_wallpaper_refresh_days = days;
		}
	}
	read_int("idle_sleep_min", g_idle_screensaver_min, 1, 60);
	read_int("ss_switch_sec", g_screensaver_switch_sec, 5, 300);
	read_int("ss_bright_pct_v2", g_screensaver_bright_pct, 10, 95);
	read_int("still_watch_on", g_still_watching_enabled, 0, 1);
	read_int("still_watch_eps", g_still_watching_eps, 2, 10);
	read_int("still_watch_sec", g_still_watching_timeout, 15, 300);
	read_int("clock_on", g_clock_enabled, 0, 1);
	read_int("clock_24h", g_clock_24h, 0, 1);
	read_int("clock_offset_hr", g_clock_offset_hours, -12, 14);
	read_int("clock_offset_min", g_clock_offset_mins, -59, 59);
	{
		const std::string repo = find_cfg_value(cfg, "update_repo");
		if (!repo.empty() && repo.find('/') != std::string::npos &&
				repo.find("YOUR_GITHUB_USER") == std::string::npos) {
			g_update_repo_slug = repo;
		}
	}
	g_update_skip_tag = find_cfg_value(cfg, "update_skip_tag");
}

int next_video_popup_duration() {
	return g_next_popup_sec;
}

void set_next_video_popup_duration(int seconds, bool save) {
	g_next_popup_sec = std::clamp(seconds, NEXT_POPUP_MIN_SEC, NEXT_POPUP_MAX_SEC);
	if (save) save_ui_cfg();
}

void step_next_video_popup_duration(int delta) {
	int next = g_next_popup_sec + delta;
	if (next > NEXT_POPUP_MAX_SEC) next = NEXT_POPUP_MIN_SEC;
	else if (next < NEXT_POPUP_MIN_SEC) next = NEXT_POPUP_MAX_SEC;
	set_next_video_popup_duration(next);
}

static const struct { const char *name; float factor; } SUB_SIZES[] = {
	{ "Small (32px \xC2\xB7 75%)",       0.76f },
	{ "Normal (42px \xC2\xB7 100%)",     1.00f },
	{ "Large (52px \xC2\xB7 125%)",      1.24f },
	{ "Extra Large (64px \xC2\xB7 150%)", 1.52f },
};

int subtitle_size_count() { return 4; }
int subtitle_size_index() { return g_sub_size; }
const char *subtitle_size_name(int index) {
	if (index < 0 || index >= 4) return SUB_SIZES[1].name;
	return SUB_SIZES[index].name;
}
float subtitle_size_multiplier() {
	return SUB_SIZES[std::clamp(g_sub_size, 0, 3)].factor;
}
int subtitle_pixel_size() {
	return (int)(SIZE_SUBTITLE.base * subtitle_size_multiplier() * ui_scale() + 0.5f);
}
void set_subtitle_size_index(int index, bool save) {
	g_sub_size = std::clamp(index, 0, 3);
	if (save) save_ui_cfg();
}
void step_subtitle_size(int delta) {
	set_subtitle_size_index((g_sub_size + delta + 4) % 4);
}

static const struct { const char *name; Color color; } SUB_COLORS[] = {
	{ "Crisp White",      rgb(0xFFFFFF) },
	{ "Cinema Yellow",    rgb(0xFFEB3B) },
	{ "Electric Cyan",    rgb(0x00E5FF) },
	{ "Soft Light Green", rgb(0x69F0AE) },
	{ "Warm Gold",        rgb(0xFFD54F) },
};

int subtitle_color_count() { return 5; }
int subtitle_color_index() { return g_sub_color; }
const char *subtitle_color_name(int index) {
	if (index < 0 || index >= 5) return SUB_COLORS[0].name;
	return SUB_COLORS[index].name;
}
Color subtitle_color() {
	return SUB_COLORS[std::clamp(g_sub_color, 0, 4)].color;
}
void set_subtitle_color_index(int index, bool save) {
	g_sub_color = std::clamp(index, 0, 4);
	if (save) save_ui_cfg();
}
void step_subtitle_color(int delta) {
	set_subtitle_color_index((g_sub_color + delta + 5) % 5);
}

static const char *SUB_STYLES[] = {
	"Translucent Box (Modern Dark)",
	"High Contrast (Solid Black Box)",
	"Text Outline & Shadow (No Box)",
	"Minimal Soft Shadow",
};

int subtitle_style_count() { return 4; }
int subtitle_style_index() { return g_sub_style; }
const char *subtitle_style_name(int index) {
	if (index < 0 || index >= 4) return SUB_STYLES[0];
	return SUB_STYLES[index];
}
void set_subtitle_style_index(int index, bool save) {
	g_sub_style = std::clamp(index, 0, 3);
	if (save) save_ui_cfg();
}
void step_subtitle_style(int delta) {
	set_subtitle_style_index((g_sub_style + delta + 4) % 4);
}

float subtitle_delay_seconds() {
	return g_sub_delay;
}
void set_subtitle_delay_seconds(float sec, bool save) {
	g_sub_delay = std::clamp(sec, -10.0f, 10.0f);
	if (save) save_ui_cfg();
}
void step_subtitle_delay(float delta) {
	float next = roundf((g_sub_delay + delta) * 10.0f) / 10.0f;
	set_subtitle_delay_seconds(next);
}

int subtitle_bg_opacity_pct() {
	return g_sub_bg_opacity_pct;
}
void set_subtitle_bg_opacity_pct(int pct, bool save) {
	g_sub_bg_opacity_pct = std::clamp(pct, 0, 100);
	if (save) save_ui_cfg();
}
void step_subtitle_bg_opacity(int delta) {
	int next = g_sub_bg_opacity_pct + delta;
	if (next > 100) next = 0;
	else if (next < 0) next = 100;
	set_subtitle_bg_opacity_pct(next, true);
}

int subtitle_vertical_offset_pct() {
	return g_sub_v_offset_pct;
}
void set_subtitle_vertical_offset_pct(int pct, bool save) {
	g_sub_v_offset_pct = std::clamp(pct, 0, 30);
	if (save) save_ui_cfg();
}
void step_subtitle_vertical_offset(int delta) {
	int next = g_sub_v_offset_pct + delta;
	if (next > 30) next = 0;
	else if (next < 0) next = 30;
	set_subtitle_vertical_offset_pct(next, true);
}

bool details_layout_android_tv() {
	return g_details_android_tv != 0;
}
void set_details_layout_android_tv(bool android_tv, bool save) {
	g_details_android_tv = android_tv ? 1 : 0;
	if (save) save_ui_cfg();
}
void toggle_details_layout() {
	set_details_layout_android_tv(!details_layout_android_tv(), true);
}

bool blur_unwatched_episodes() {
	return g_blur_unwatched != 0;
}
void set_blur_unwatched_episodes(bool blur, bool save) {
	g_blur_unwatched = blur ? 1 : 0;
	if (save) save_ui_cfg();
}
void toggle_blur_unwatched_episodes() {
	set_blur_unwatched_episodes(!blur_unwatched_episodes(), true);
}

static const int CACHE_LIMITS_MB[] = { 0, 100, 250, 500 };
int image_cache_limit_mb() {
	return g_img_cache_mb;
}
void set_image_cache_limit_mb(int mb, bool save) {
	g_img_cache_mb = mb;
	if (save) save_ui_cfg();
}
void step_image_cache_limit(int delta) {
	int idx = 3;
	for (int i = 0; i < 4; i++) {
		if (CACHE_LIMITS_MB[i] == g_img_cache_mb) { idx = i; break; }
	}
	idx = (idx + delta + 4) % 4;
	set_image_cache_limit_mb(CACHE_LIMITS_MB[idx], true);
}

bool screensaver_enabled() {
	return g_screensaver_enabled != 0;
}
void set_screensaver_enabled(bool enabled, bool save) {
	g_screensaver_enabled = enabled ? 1 : 0;
	if (save) save_ui_cfg();
}
void toggle_screensaver_enabled() {
	set_screensaver_enabled(!screensaver_enabled(), true);
}
int wallpaper_refresh_interval_days() {
	return g_wallpaper_refresh_days;
}
void set_wallpaper_refresh_interval_days(int days, bool save) {
	g_wallpaper_refresh_days = days == 1 ? 1 : 7;
	if (save) save_ui_cfg();
}
void step_wallpaper_refresh_interval(int direction) {
	if (direction == 0) return;
	set_wallpaper_refresh_interval_days(g_wallpaper_refresh_days == 1 ? 7 : 1, true);
}

static const int IDLE_SLEEP_MINS[] = { 1, 2, 3, 5, 10, 15, 20, 30 };
static const int IDLE_SLEEP_COUNT = 8;
int idle_screensaver_minutes() {
	return g_idle_screensaver_min;
}
void set_idle_screensaver_minutes(int minutes, bool save) {
	g_idle_screensaver_min = std::clamp(minutes, 1, 60);
	if (save) save_ui_cfg();
}
void step_idle_screensaver_minutes(int delta) {
	int idx = 3;
	for (int i = 0; i < IDLE_SLEEP_COUNT; i++) {
		if (IDLE_SLEEP_MINS[i] == g_idle_screensaver_min) { idx = i; break; }
	}
	idx = (idx + delta + IDLE_SLEEP_COUNT) % IDLE_SLEEP_COUNT;
	set_idle_screensaver_minutes(IDLE_SLEEP_MINS[idx], true);
}

static const int SS_SWITCH_SECS[] = { 10, 15, 20, 30, 45, 60, 90, 120 };
static const int SS_SWITCH_COUNT = 8;
int screensaver_switch_seconds() {
	return g_screensaver_switch_sec;
}
void set_screensaver_switch_seconds(int seconds, bool save) {
	g_screensaver_switch_sec = std::clamp(seconds, 5, 300);
	if (save) save_ui_cfg();
}
void step_screensaver_switch_seconds(int delta) {
	int idx = 2;
	for (int i = 0; i < SS_SWITCH_COUNT; i++) {
		if (SS_SWITCH_SECS[i] == g_screensaver_switch_sec) { idx = i; break; }
	}
	idx = (idx + delta + SS_SWITCH_COUNT) % SS_SWITCH_COUNT;
	set_screensaver_switch_seconds(SS_SWITCH_SECS[idx], true);
}

static const int SS_BRIGHT_PCTS[] = { 15, 25, 35, 50, 65, 75, 85, 95 };
static const int SS_BRIGHT_COUNT = 8;
int screensaver_brightness_pct() {
	return g_screensaver_bright_pct;
}
void set_screensaver_brightness_pct(int pct, bool save) {
	g_screensaver_bright_pct = std::clamp(pct, 10, 95);
	if (save) save_ui_cfg();
}
void step_screensaver_brightness_pct(int delta) {
	int idx = 5;
	for (int i = 0; i < SS_BRIGHT_COUNT; i++) {
		if (SS_BRIGHT_PCTS[i] == g_screensaver_bright_pct) { idx = i; break; }
	}
	idx = (idx + delta + SS_BRIGHT_COUNT) % SS_BRIGHT_COUNT;
	set_screensaver_brightness_pct(SS_BRIGHT_PCTS[idx], true);
}

bool still_watching_enabled() {
	return g_still_watching_enabled != 0;
}
void set_still_watching_enabled(bool enabled, bool save) {
	g_still_watching_enabled = enabled ? 1 : 0;
	if (save) save_ui_cfg();
}
void toggle_still_watching_enabled() {
	set_still_watching_enabled(!still_watching_enabled(), true);
}

int still_watching_episodes() {
	return g_still_watching_eps;
}
void set_still_watching_episodes(int count, bool save) {
	g_still_watching_eps = std::clamp(count, 2, 10);
	if (save) save_ui_cfg();
}
void step_still_watching_episodes(int delta) {
	int next = g_still_watching_eps + delta;
	if (next > 10) next = 2;
	else if (next < 2) next = 10;
	set_still_watching_episodes(next, true);
}

static const int SW_TIMEOUT_SECS[] = { 30, 45, 60, 90, 120, 180 };
static const int SW_TIMEOUT_COUNT = 6;
int still_watching_timeout_sec() {
	return g_still_watching_timeout;
}
void set_still_watching_timeout_sec(int seconds, bool save) {
	g_still_watching_timeout = std::clamp(seconds, 15, 300);
	if (save) save_ui_cfg();
}
void step_still_watching_timeout_sec(int delta) {
	int idx = 2;
	for (int i = 0; i < SW_TIMEOUT_COUNT; i++) {
		if (SW_TIMEOUT_SECS[i] == g_still_watching_timeout) { idx = i; break; }
	}
	idx = (idx + delta + SW_TIMEOUT_COUNT) % SW_TIMEOUT_COUNT;
	set_still_watching_timeout_sec(SW_TIMEOUT_SECS[idx], true);
}

bool clock_enabled() {
	return g_clock_enabled != 0;
}
void set_clock_enabled(bool enabled, bool save) {
	g_clock_enabled = enabled ? 1 : 0;
	if (save) save_ui_cfg();
}
void toggle_clock_enabled() {
	set_clock_enabled(!clock_enabled(), true);
}

bool clock_24h_format() {
	return g_clock_24h != 0;
}
void set_clock_24h_format(bool is_24h, bool save) {
	g_clock_24h = is_24h ? 1 : 0;
	if (save) save_ui_cfg();
}
void toggle_clock_24h_format() {
	set_clock_24h_format(!clock_24h_format(), true);
}

int clock_offset_hours() {
	return g_clock_offset_hours;
}
void set_clock_offset_hours(int hours, bool save) {
	g_clock_offset_hours = std::clamp(hours, -12, 14);
	if (save) save_ui_cfg();
}
void step_clock_offset_hours(int delta) {
	int next = g_clock_offset_hours + delta;
	if (next > 14) next = -12;
	else if (next < -12) next = 14;
	set_clock_offset_hours(next, true);
}

int clock_offset_minutes() {
	return g_clock_offset_mins;
}
void set_clock_offset_minutes(int minutes, bool save) {
	g_clock_offset_mins = std::clamp(minutes, -59, 59);
	if (save) save_ui_cfg();
}
void step_clock_offset_minutes(int delta) {
	int next = g_clock_offset_mins + delta;
	if (next > 59) next = -59;
	else if (next < -59) next = 59;
	set_clock_offset_minutes(next, true);
}

std::string format_clock_time() {
	std::time_t raw_t = std::time(nullptr);
	if (raw_t <= 0) raw_t = (std::time_t)platform::unix_time();
	raw_t += (std::time_t)(g_clock_offset_hours * 3600 + g_clock_offset_mins * 60);
	struct tm tm_buf;
	memset(&tm_buf, 0, sizeof(tm_buf));
#if defined(_WIN32)
	localtime_s(&tm_buf, &raw_t);
#else
	localtime_r(&raw_t, &tm_buf);
#endif
	char buf[32];
	if (g_clock_24h != 0) {
		snprintf(buf, sizeof(buf), "%02d:%02d", tm_buf.tm_hour, tm_buf.tm_min);
	} else {
		const bool pm = tm_buf.tm_hour >= 12;
		int h12 = tm_buf.tm_hour % 12;
		if (h12 == 0) h12 = 12;
		snprintf(buf, sizeof(buf), "%d:%02d %s", h12, tm_buf.tm_min, pm ? "PM" : "AM");
	}
	return buf;
}

} // namespace theme
