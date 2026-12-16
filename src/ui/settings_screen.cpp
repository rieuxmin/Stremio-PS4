#include "settings_screen.h"
#include "../core/i18n.h"
#include "../core/stremio.h"
#include "../core/updater.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "../video/video_player.h"
#include "components.h"
#include "layout.h"
#include "screensaver.h"
#include "sponsorblock.h"
#include "theme.h"
#include "../core/color_contrast.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <new>

namespace {
using theme::S;
const float MARGIN_X = 120;
const float SIGN_OUT_CONFIRM_SECONDS = 3.0f;

Color contrast_fg(const Color &bg) {
	const uint32_t packed = ((uint32_t)(std::clamp(bg.r, 0.0f, 1.0f) * 255.0f) << 16) |
			((uint32_t)(std::clamp(bg.g, 0.0f, 1.0f) * 255.0f) << 8) |
			(uint32_t)(std::clamp(bg.b, 0.0f, 1.0f) * 255.0f);
	return rgb(color_contrast::best_text(packed));
}

std::string format_mb_str(uint64_t bytes) {
	char buf[32];
	snprintf(buf, sizeof(buf), "%.1f MB", (double)bytes / (1024.0 * 1024.0));
	return buf;
}

const char *submenu_title(int sub) {
	switch (sub) {
		case 1: return "Display & Interface";
		case 2: return "Playback";
		case 3: return "Clock & Screensaver";
		case 4: return "Storage";
		case 5: return "Account, Language & Updates";
		case 6: return "Subtitles";
		default: return "Settings";
	}
}
} // namespace

SettingsScreen::SettingsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	avplayer_ = VideoPlayer::hardware_selected();
	autoplay_ = VideoPlayer::autoplay_selected();
	refresh_items();
}

SettingsScreen::~SettingsScreen() {
	release_theme_picker_texture();
}

void SettingsScreen::release_theme_picker_texture() {
	if (theme_picker_texture_.valid()) glDeleteTextures(1, &theme_picker_texture_.id);
	if (theme_hue_texture_.valid()) glDeleteTextures(1, &theme_hue_texture_.id);
	theme_picker_texture_ = Texture{};
	theme_hue_texture_ = Texture{};
	theme_hue_texture_attempted_ = false;
	theme_picker_texture_h_ = -1;
}

void SettingsScreen::enter_submenu(Submenu sub) {
	root_index_ = index_;
	submenu_ = sub;
	index_ = 1; // start on the first setting below "Back to Settings Categories"
	scroll_ = 0;
	sign_out_armed_ = 0;
	items_.clear();
	refresh_items();
	if (index_ >= (int)items_.size()) index_ = std::max(0, (int)items_.size() - 1);
}

void SettingsScreen::return_to_root() {
	submenu_ = Submenu::ROOT;
	index_ = root_index_;
	scroll_ = 0;
	sign_out_armed_ = 0;
	items_.clear();
	refresh_items();
	if (index_ >= (int)items_.size()) index_ = std::max(0, (int)items_.size() - 1);
}

void SettingsScreen::refresh_items() {
	std::vector<Item> items;

	if (submenu_ == Submenu::ROOT) {
		// 1. Interface
		{
			Item it;
			it.id = ActionId::OPEN_INTERFACE;
			it.label = "Display & Interface";
			it.subtitle = "Resolution, scale, theme and layout";
			it.value = std::string(theme::color_scheme_name(theme::color_scheme_index())) +
					(theme::custom_palette_active() ? " (custom)" : "") + " \xC2\xB7 " +
					std::to_string(theme::ui_scale_percent()) + "%";
			it.swatches = true;
			items.push_back(it);
		}
		// 2. Playback & Subtitles
		{
			Item it;
			it.id = ActionId::OPEN_PLAYBACK;
			it.label = "Playback";
			it.subtitle = "Decoder, autoplay and viewing prompts";
			it.value = std::string("Autoplay ") + (autoplay_ ? "On" : "Off");
			items.push_back(it);
		}
		{
			Item it;
			it.id = ActionId::OPEN_SUBTITLES;
			it.label = "Subtitles";
			it.subtitle = "Size, color, style, position and timing";
			it.value = theme::subtitle_size_name(theme::subtitle_size_index());
			items.push_back(it);
		}
		// 3. Clock & screensaver
		{
			Item it;
			it.id = ActionId::OPEN_SCREENSAVER;
			it.label = "Clock & Screensaver";
			it.subtitle = "Clock, idle display and wallpaper collection";
			char buf[96];
			snprintf(buf, sizeof(buf), "%s \xC2\xB7 %s \xC2\xB7 %s",
					theme::clock_enabled()
							? (theme::clock_24h_format() ? "24h" : "12h")
							: "Clock off",
					theme::screensaver_enabled()
							? "Saver on"
							: "Saver off",
					screensaver::status_text().c_str());
			it.value = buf;
			items.push_back(it);
		}
		// 4. Storage
		{
			Item it;
			it.id = ActionId::OPEN_STORAGE;
			it.label = "Storage";
			it.subtitle = "Image cache size and cleanup";
			const double used_mb = images::disk_cache_bytes() / (1024.0 * 1024.0);
			const int limit_mb = theme::image_cache_limit_mb();
			char buf[96];
			if (limit_mb <= 0) {
				snprintf(buf, sizeof(buf), "Off \xC2\xB7 %.1f MB", used_mb);
			} else {
				const int pct = (int)(images::disk_cache_usage_ratio() * 100.0f + 0.5f);
				snprintf(buf, sizeof(buf), "%d / %d MB \xC2\xB7 %d%%", (int)used_mb, limit_mb, pct);
			}
			it.value = buf;
			items.push_back(it);
		}
		// 5. Account & Updates
		{
			Item it;
			it.id = ActionId::OPEN_ACCOUNT;
			it.label = "Account, Language & Updates";
			it.subtitle = "Language, software updates and sign out";
			const auto &cur = i18n::current_language();
			const updater::Status ust = updater::status();
			if (ust.state == updater::State::AVAILABLE) {
				it.value = "Update " + ust.latest_version;
			} else if (ust.state == updater::State::READY_TO_INSTALL) {
				it.value = "Update ready";
			} else {
				it.value = std::string(cur.native_name) + " \xC2\xB7 " +
						(stremio().user_email().empty() ? "Signed out" : "Signed in");
			}
			items.push_back(it);
		}
	} else {
		// Common Back Row at index 0 of every submenu
		{
			Item back;
			back.id = ActionId::BACK_TO_ROOT;
			back.label = "\xE2\x86\x90  Back";
			back.back_row = true;
			items.push_back(back);
		}

		if (submenu_ == Submenu::INTERFACE) {
			const theme::DisplayResolution &disp = theme::current_display_resolution();
			Item dr;
			dr.id = ActionId::DISPLAY_RES;
			dr.label = "Display resolution";
			dr.value = disp.label;
			dr.aspect_badge = true;
			items.push_back(dr);

			const int pct = theme::ui_scale_percent();
			const float t = (float)(pct - theme::UI_SCALE_MIN_PCT) / (float)(theme::UI_SCALE_MAX_PCT - theme::UI_SCALE_MIN_PCT);
			Item uis;
			uis.id = ActionId::UI_SCALE;
			uis.label = "UI scale";
			uis.value = std::to_string(pct) + "%";
			uis.slider = true;
			uis.slider_progress = std::clamp(t, 0.0f, 1.0f);
			items.push_back(uis);

			const int hpct = theme::home_scale_percent();
			const float ht = (float)(hpct - theme::HOME_SCALE_MIN_PCT) / (float)(theme::HOME_SCALE_MAX_PCT - theme::HOME_SCALE_MIN_PCT);
			Item hs;
			hs.id = ActionId::HOME_SCALE;
			hs.label = "Home screen row scale";
			hs.value = std::to_string(hpct) + "%";
			hs.slider = true;
			hs.slider_progress = std::clamp(ht, 0.0f, 1.0f);
			items.push_back(hs);

			const int scheme = theme::color_scheme_index();
			Item cs;
			cs.id = ActionId::COLOR_SCHEME;
			cs.label = "Theme";
			cs.value = std::string(theme::color_scheme_name(scheme)) +
					(theme::custom_palette_active() ? " (custom)" : "");
			cs.swatches = true;
			items.push_back(cs);

			Item tc;
			tc.id = ActionId::TEXT_COLOR;
			tc.label = "Text color";
			tc.value = theme::text_color_name(theme::text_color_index());
			tc.text_swatch = true;
			items.push_back(tc);

			Item dl;
			dl.id = ActionId::DETAILS_LAYOUT;
			dl.label = "Details layout";
			dl.value = theme::details_layout_android_tv()
					? "Side-scroll"
					: "Classic split";
			items.push_back(dl);

			Item bu;
			bu.id = ActionId::BLUR_UNWATCHED;
			bu.label = "Blur unwatched episodes";
			bu.value = theme::blur_unwatched_episodes()
					? "On"
					: "Off";
			items.push_back(bu);
		} else if (submenu_ == Submenu::PLAYBACK) {
#if defined(STREMIO_PS4)
			Item vb;
			vb.id = ActionId::VIDEO_BACKEND;
			vb.label = "Video decoder";
			vb.value = avplayer_ ? "Hardware (MP4 / H.264)" : "FFmpeg (MKV / HEVC / E-AC3)";
			items.push_back(vb);
#endif
			Item ap;
			ap.id = ActionId::AUTOPLAY_NEXT;
			ap.label = "Autoplay next episode";
			ap.value = autoplay_ ? "On" : "Off";
			items.push_back(ap);

			const int np_sec = theme::next_video_popup_duration();
			Item np;
			np.id = ActionId::NEXT_POPUP_DURATION;
			np.label = "Next episode countdown";
			np.value = std::to_string(np_sec) + " s";
			np.slider = true;
			np.slider_progress = std::clamp((float)(np_sec - 3) / (float)(20 - 3), 0.0f, 1.0f);
			items.push_back(np);

			Item swon;
			swon.id = ActionId::STILL_WATCHING_TOGGLE;
			swon.label = "Still Watching prompt";
			swon.value = theme::still_watching_enabled() ? "On" : "Off";
			items.push_back(swon);

			Item sweps;
			sweps.id = ActionId::STILL_WATCHING_EPISODES;
			sweps.label = "Episodes before prompt";
			const int eps = theme::still_watching_episodes();
			sweps.value = std::to_string(eps);
			items.push_back(sweps);

			Item swsec;
			swsec.id = ActionId::STILL_WATCHING_TIMEOUT;
			swsec.label = "Prompt timeout";
			const int wsec = theme::still_watching_timeout_sec();
			swsec.value = std::to_string(wsec) + " s";
			items.push_back(swsec);

			Item sponsor;
			sponsor.id = ActionId::SPONSORBLOCK;
			sponsor.label = "SponsorBlock privacy and skipping";
			sponsor.value = sponsorblock::enabled()
					? "On \xC2\xB7 YouTube ID to sponsor.ajay.app"
					: "Off \xC2\xB7 YouTube ID sent only when enabled";
			items.push_back(sponsor);
		} else if (submenu_ == Submenu::SUBTITLES) {
			Item ss;
			ss.id = ActionId::SUBTITLE_SIZE;
			ss.label = "Subtitle size";
			ss.value = theme::subtitle_size_name(theme::subtitle_size_index());
			items.push_back(ss);

			Item sc;
			sc.id = ActionId::SUBTITLE_COLOR;
			sc.label = "Subtitle color";
			sc.value = theme::subtitle_color_name(theme::subtitle_color_index());
			items.push_back(sc);

			Item st;
			st.id = ActionId::SUBTITLE_STYLE;
			st.label = "Subtitle style";
			st.value = theme::subtitle_style_name(theme::subtitle_style_index());
			items.push_back(st);

			const int sb_op = theme::subtitle_bg_opacity_pct();
			Item sbo;
			sbo.id = ActionId::SUBTITLE_BG_OPACITY;
			sbo.label = "Subtitle background opacity";
			sbo.value = std::to_string(sb_op) + "%";
			sbo.slider = true;
			sbo.slider_progress = std::clamp((float)sb_op / 100.0f, 0.0f, 1.0f);
			items.push_back(sbo);

			const int sb_vo = theme::subtitle_vertical_offset_pct();
			Item sbv;
			sbv.id = ActionId::SUBTITLE_VERTICAL_OFFSET;
			sbv.label = "Subtitle vertical position";
			sbv.value = std::to_string(sb_vo) + "% from bottom";
			sbv.slider = true;
			sbv.slider_progress = std::clamp((float)sb_vo / 30.0f, 0.0f, 1.0f);
			items.push_back(sbv);

			char del_buf[48];
			const float sdel = theme::subtitle_delay_seconds();
			if (std::fabs(sdel) < 0.05f) {
				snprintf(del_buf, sizeof(del_buf), "0.0 s (In sync)");
			} else {
				snprintf(del_buf, sizeof(del_buf), "%+.1f s (%+d ms)", sdel, (int)(sdel * 1000.0f));
			}
			Item sd;
			sd.id = ActionId::SUBTITLE_DELAY;
			sd.label = "Subtitle delay";
			sd.value = del_buf;
			items.push_back(sd);

		} else if (submenu_ == Submenu::SCREENSAVER) {
			Item clkon;
			clkon.id = ActionId::CLOCK_TOGGLE;
			clkon.label = "Show clock";
			clkon.value = theme::clock_enabled() ? "On" : "Off";
			items.push_back(clkon);

			Item clkfmt;
			clkfmt.id = ActionId::CLOCK_FORMAT;
			clkfmt.label = "Time format";
			clkfmt.value = theme::clock_24h_format()
					? "24-hour"
					: "12-hour";
			items.push_back(clkfmt);

			{
				const int ohr = theme::clock_offset_hours();
				char hbuf[96];
				snprintf(hbuf, sizeof(hbuf), "%s  (%+d %s)",
						theme::format_clock_time().c_str(), ohr, std::abs(ohr) == 1 ? "hr" : "hrs");
				Item clkhr;
				clkhr.id = ActionId::CLOCK_OFFSET_HOURS;
				clkhr.label = "Hour offset";
				clkhr.value = hbuf;
				items.push_back(clkhr);
			}

			{
				const int omin = theme::clock_offset_minutes();
				char mbuf[96];
				snprintf(mbuf, sizeof(mbuf), "%s  (%+d min)",
						theme::format_clock_time().c_str(), omin);
				Item clkmin;
				clkmin.id = ActionId::CLOCK_OFFSET_MINUTES;
				clkmin.label = "Minute offset";
				clkmin.value = mbuf;
				items.push_back(clkmin);
			}

			Item sson;
			sson.id = ActionId::SCREENSAVER_TOGGLE;
			sson.label = "Online wallpapers";
			sson.value = theme::screensaver_enabled()
					? "On · 1080p"
					: "Off";
			items.push_back(sson);

			const struct { ActionId id; const char *name; } categories[] = {
				{ ActionId::WALLPAPER_NATURE, "Nature" }, { ActionId::WALLPAPER_SPACE, "Space" },
				{ ActionId::WALLPAPER_ART, "Art" }, { ActionId::WALLPAPER_MUSIC, "Music" },
				{ ActionId::WALLPAPER_CARS, "Cars" }
			};
			for (int i = 0; i < 5; ++i) {
				Item category;
				category.id = categories[i].id;
				category.label = std::string(categories[i].name) + " wallpapers";
				category.value = screensaver::category_enabled(i) ? "On" : "Off";
				items.push_back(category);
			}

			Item refresh_interval;
			refresh_interval.id = ActionId::WALLPAPER_REFRESH_INTERVAL;
			refresh_interval.label = "Gallery check";
			refresh_interval.value = theme::wallpaper_refresh_interval_days() == 1 ? "Daily" : "Weekly";
			items.push_back(refresh_interval);

			Item idl;
			idl.id = ActionId::IDLE_SLEEP_MINUTES;
			idl.label = "Idle timeout";
			const int imin = theme::idle_screensaver_minutes();
			idl.value = std::to_string(imin) + " min";
			items.push_back(idl);

			const int bpct = theme::screensaver_brightness_pct();
			const float bt = (float)(bpct - 15) / (float)(95 - 15);
			Item br;
			br.id = ActionId::SCREENSAVER_BRIGHTNESS;
			br.label = "Brightness";
			br.value = std::to_string(bpct) + "%";
			br.slider = true;
			br.slider_progress = std::clamp(bt, 0.0f, 1.0f);
			items.push_back(br);

			Item prev;
			prev.id = ActionId::PREVIEW_SCREENSAVER;
			prev.label = "Preview screensaver";
			prev.value = screensaver::status_text();
			items.push_back(prev);

			Item refresh_wallpapers;
			refresh_wallpapers.id = ActionId::REFRESH_WALLPAPERS;
			refresh_wallpapers.label = "Refresh wallpaper set";
			refresh_wallpapers.value = "Check reviewed images now";
			items.push_back(refresh_wallpapers);

			Item credits;
			credits.id = ActionId::WALLPAPER_CREDITS;
			credits.label = "Wallpaper collection & credits";
			credits.value = "Include or exclude images";
			items.push_back(credits);
		} else if (submenu_ == Submenu::STORAGE) {
			const double used_mb = images::disk_cache_bytes() / (1024.0 * 1024.0);
			const size_t count = images::disk_cache_count();
			const int limit_mb = theme::image_cache_limit_mb();

			Item lim;
			lim.id = ActionId::CACHE_LIMIT;
			lim.label = "Image cache limit";
			if (limit_mb <= 0) {
				char ubuf[96];
				snprintf(ubuf, sizeof(ubuf), "Disabled (%.1f MB on disk \xC2\xB7 %zu images)", used_mb, count);
				lim.value = ubuf;
			} else {
				const float ratio = images::disk_cache_usage_ratio();
				const int pct = (int)(ratio * 100.0f + 0.5f);
				char ubuf[112];
				snprintf(ubuf, sizeof(ubuf), "%.1f / %d MB (%d%% \xC2\xB7 %zu images)", used_mb, limit_mb, pct, count);
				lim.value = ubuf;
				lim.slider = true;
				lim.slider_progress = std::clamp(ratio, 0.0f, 1.0f);
			}
			items.push_back(lim);

			char clear_buf[64];
			snprintf(clear_buf, sizeof(clear_buf), "Clear %zu cached images (%.1f MB)", count, used_mb);
			Item clr;
			clr.id = ActionId::CLEAR_CACHE;
			clr.label = "Clear image cache";
			clr.value = clear_buf;
			items.push_back(clr);
		} else if (submenu_ == Submenu::ACCOUNT) {
			Item lang;
			lang.id = ActionId::LANGUAGE;
			lang.label = "Language";
			const auto &cur_lang = i18n::current_language();
			lang.value = std::string(cur_lang.native_name) + " (" + cur_lang.english_name + ")   \xE2\x80\xBA";
			items.push_back(lang);

			const updater::Status ust = updater::status();
			Item upd;
			upd.id = ActionId::APP_UPDATES;
			upd.label = "App updates";
			if (ust.state == updater::State::DOWNLOADING) {
				const int pct = ust.total_bytes > 0 ? (int)((ust.downloaded_bytes * 100) / ust.total_bytes) : 0;
				upd.value = "Downloading PKG (" + std::to_string(pct) + "%)   \xE2\x80\xBA";
			} else if (ust.state == updater::State::READY_TO_INSTALL) {
				upd.value = "PKG Ready in /data/pkg/   \xE2\x80\xBA";
			} else if (ust.state == updater::State::AVAILABLE) {
				upd.value = "Update v" + ust.latest_version + " Ready!   \xE2\x80\xBA";
			} else if (ust.state == updater::State::CHECKING) {
				upd.value = "Checking GitHub Releases...   \xE2\x80\xBA";
			} else if (ust.state == updater::State::UP_TO_DATE) {
				upd.value = std::string("Up to date (v") + APP_VERSION + ")   \xE2\x80\xBA";
			} else if (ust.state == updater::State::NOT_CONFIGURED) {
				upd.value = "Configure GitHub repo in ui_scale.cfg   \xE2\x80\xBA";
			} else if (ust.state == updater::State::ERROR) {
				upd.value = "Check failed \xC2\xB7 Press \xC3\x97 to retry   \xE2\x80\xBA";
			} else {
				upd.value = std::string("v") + APP_VERSION + " \xC2\xB7 Check for Updates   \xE2\x80\xBA";
			}
			items.push_back(upd);

			const bool armed = sign_out_armed_ > 0;
			Item out;
			out.id = ActionId::SIGN_OUT;
			out.label = armed
					? "Press \xC3\x97 again to confirm sign out"
					: ("Sign out of Stremio (" + stremio().user_email() + ")");
			out.value = armed ? "Confirm within 3s" : "Press \xC3\x97 to sign out";
			out.danger = armed;
			items.push_back(out);
		}
	}

	for (size_t i = 0; i < items.size() && i < items_.size(); i++) items[i].focus = items_[i].focus;
	items_.swap(items);
}

void SettingsScreen::step_scale(int delta_pct) {
	const int prev = theme::ui_scale_percent();
	theme::set_ui_scale_percent(prev + delta_pct);
	if (theme::ui_scale_percent() != prev) {
		fonts_.apply_scale();
		bar_.show_toast("App UI scale: " + std::to_string(theme::ui_scale_percent()) + "%");
	}
}

void SettingsScreen::step_home_scale(int delta_pct) {
	const int prev = theme::home_scale_percent();
	theme::set_home_scale_percent(prev + delta_pct);
	if (theme::home_scale_percent() != prev) {
		bar_.show_toast("Home screen scale: " + std::to_string(theme::home_scale_percent()) + "%");
	}
}

void SettingsScreen::step_resolution(int delta) {
	const int count = theme::display_resolution_count();
	const int next = (theme::display_resolution_index() + delta + count) % count;
	theme::set_display_resolution(next);
	fonts_.apply_scale();
	bar_.show_toast(std::string("Display: ") + theme::current_display_resolution().label);
}

void SettingsScreen::step_scheme(int delta) {
	const int next = (theme::color_scheme_index() + delta + theme::color_scheme_count()) % theme::color_scheme_count();
	theme::set_color_scheme(next);
	bar_.show_toast(std::string("Theme: ") + theme::color_scheme_name(theme::color_scheme_index()));
}

void SettingsScreen::open_text_wheel() {
	studio_control_ = 0;
	load_text_hsv();
	text_wheel_open_ = true;
}

void SettingsScreen::load_text_hsv() {
	uint32_t hex = 0xFFFFFF;
	if (theme::text_color_index() == theme::text_color_count() - 1) {
		hex = theme::custom_text_color_rgb();
	} else {
		const Color c = theme::text_color_preview(theme::text_color_index());
		const uint32_t r = (uint32_t)std::clamp((int)(c.r * 255.0f + 0.5f), 0, 255);
		const uint32_t g = (uint32_t)std::clamp((int)(c.g * 255.0f + 0.5f), 0, 255);
		const uint32_t b = (uint32_t)std::clamp((int)(c.b * 255.0f + 0.5f), 0, 255);
		hex = (r << 16) | (g << 8) | b;
	}
	theme::rgb_hex_to_hsv(hex, studio_h_, studio_s_, studio_v_);
}

void SettingsScreen::apply_text_hsv() {
	const uint32_t hex = theme::hsv_to_rgb_hex(studio_h_, studio_s_, studio_v_);
	theme::set_custom_text_color_rgb(hex, true);
}

void SettingsScreen::step_left_right(int dir) {
	if (index_ < 0 || index_ >= (int)items_.size()) return;
	switch (items_[index_].id) {
		case ActionId::LANGUAGE: {
			const int count = i18n::language_count();
			const int cur = i18n::current_language_index();
			const int next = (cur + dir + count) % count;
			i18n::set_language(next);
			bar_.show_toast(std::string("Language: ") + i18n::current_language().native_name);
			break;
		}
		case ActionId::UI_SCALE:
			step_scale(dir * theme::UI_SCALE_STEP_PCT);
			break;
		case ActionId::HOME_SCALE:
			step_home_scale(dir * theme::HOME_SCALE_STEP_PCT);
			break;
		case ActionId::DISPLAY_RES:
			step_resolution(dir);
			break;
		case ActionId::COLOR_SCHEME:
			step_scheme(dir);
			break;
		case ActionId::TEXT_COLOR:
			theme::step_text_color(dir);
			bar_.show_toast(std::string("App text color: ") + theme::text_color_name(theme::text_color_index()));
			break;
		case ActionId::DETAILS_LAYOUT:
			theme::toggle_details_layout();
			bar_.show_toast(theme::details_layout_android_tv()
					? "Details layout: Side-scroll"
					: "Details layout: Classic split");
			break;
		case ActionId::BLUR_UNWATCHED:
			theme::toggle_blur_unwatched_episodes();
			bar_.show_toast(theme::blur_unwatched_episodes()
					? "Episode blur: On"
					: "Episode blur: Off");
			break;
		case ActionId::VIDEO_BACKEND:
			avplayer_ = !avplayer_;
			VideoPlayer::select_hardware(avplayer_);
			bar_.show_toast(avplayer_ ? "Video decoder: Hardware" : "Video decoder: FFmpeg");
			break;
		case ActionId::AUTOPLAY_NEXT:
			autoplay_ = !autoplay_;
			VideoPlayer::select_autoplay(autoplay_);
			bar_.show_toast(autoplay_ ? "Autoplay: On" : "Autoplay: Off");
			break;
		case ActionId::NEXT_POPUP_DURATION:
			theme::step_next_video_popup_duration(dir);
			bar_.show_toast("Next video popup: " + std::to_string(theme::next_video_popup_duration()) + "s");
			break;
		case ActionId::SUBTITLE_SIZE:
			theme::step_subtitle_size(dir);
			fonts_.apply_scale();
			bar_.show_toast(std::string("Subtitle size: ") + theme::subtitle_size_name(theme::subtitle_size_index()));
			break;
		case ActionId::SUBTITLE_COLOR:
			theme::step_subtitle_color(dir);
			bar_.show_toast(std::string("Subtitle color: ") + theme::subtitle_color_name(theme::subtitle_color_index()));
			break;
		case ActionId::SUBTITLE_STYLE:
			theme::step_subtitle_style(dir);
			bar_.show_toast(std::string("Subtitle style: ") + theme::subtitle_style_name(theme::subtitle_style_index()));
			break;
		case ActionId::SUBTITLE_BG_OPACITY:
			theme::step_subtitle_bg_opacity(dir * 10);
			bar_.show_toast("Subtitle background opacity: " + std::to_string(theme::subtitle_bg_opacity_pct()) + "%");
			break;
		case ActionId::SUBTITLE_VERTICAL_OFFSET:
			theme::step_subtitle_vertical_offset(dir * 2);
			bar_.show_toast("Subtitle vertical position: " + std::to_string(theme::subtitle_vertical_offset_pct()) + "% from bottom");
			break;
		case ActionId::SUBTITLE_DELAY: {
			theme::step_subtitle_delay(dir * 0.1f);
			char b[48];
			snprintf(b, sizeof(b), "Subtitle delay: %+.1fs", theme::subtitle_delay_seconds());
			bar_.show_toast(b);
			break;
		}
		case ActionId::SCREENSAVER_TOGGLE:
			theme::toggle_screensaver_enabled();
			bar_.show_toast(theme::screensaver_enabled()
					? "Online wallpapers: On"
					: "Online wallpapers: Off");
			break;
		case ActionId::WALLPAPER_NATURE:
		case ActionId::WALLPAPER_SPACE:
		case ActionId::WALLPAPER_ART:
		case ActionId::WALLPAPER_MUSIC:
		case ActionId::WALLPAPER_CARS: {
			const int category = static_cast<int>(items_[index_].id) - static_cast<int>(ActionId::WALLPAPER_NATURE);
			bar_.show_toast(screensaver::toggle_category(category)
					? (screensaver::category_enabled(category) ? "Category enabled" : "Category disabled")
					: "Couldn't save wallpaper preference");
			break;
		}
		case ActionId::WALLPAPER_REFRESH_INTERVAL:
			theme::step_wallpaper_refresh_interval(dir);
			bar_.show_toast("Gallery check: " +
					std::string(theme::wallpaper_refresh_interval_days() == 1 ? "Daily" : "Weekly"));
			break;
		case ActionId::IDLE_SLEEP_MINUTES:
			theme::step_idle_screensaver_minutes(dir);
			bar_.show_toast("Idle timeout: " + std::to_string(theme::idle_screensaver_minutes()) + " min");
			break;
		case ActionId::SCREENSAVER_BRIGHTNESS:
			theme::step_screensaver_brightness_pct(dir);
			bar_.show_toast("Screensaver brightness: " + std::to_string(theme::screensaver_brightness_pct()) + "%");
			break;
		case ActionId::STILL_WATCHING_TOGGLE:
			theme::toggle_still_watching_enabled();
			bar_.show_toast(theme::still_watching_enabled()
					? "Still Watching prompt: On"
					: "Still Watching prompt: Off");
			break;
		case ActionId::STILL_WATCHING_EPISODES:
			theme::step_still_watching_episodes(dir);
			bar_.show_toast("Prompt after " + std::to_string(theme::still_watching_episodes()) + " episodes");
			break;
		case ActionId::STILL_WATCHING_TIMEOUT:
			theme::step_still_watching_timeout_sec(dir);
			bar_.show_toast("Prompt timeout: " + std::to_string(theme::still_watching_timeout_sec()) + " s");
			break;
		case ActionId::SPONSORBLOCK:
			if (dir < 0 && sponsorblock::enabled()) {
				bar_.show_toast(sponsorblock::set_enabled(false)
						? "SponsorBlock: Off"
						: "Couldn't save SponsorBlock setting");
			} else if (dir > 0 && !sponsorblock::enabled()) {
				sponsor_consent_open_ = true;
			}
			break;
		case ActionId::PREVIEW_SCREENSAVER:
			screensaver::preview();
			break;
		case ActionId::WALLPAPER_CREDITS:
			wallpaper_credits_scroll_ = 0;
			wallpaper_credit_index_ = 0;
			wallpaper_credits_open_ = true;
			break;
		case ActionId::CLOCK_TOGGLE:
			theme::toggle_clock_enabled();
			bar_.show_toast(theme::clock_enabled() ? "Clock: On" : "Clock: Off");
			break;
		case ActionId::CLOCK_FORMAT:
			theme::toggle_clock_24h_format();
			bar_.show_toast(theme::clock_24h_format() ? "Time format: 24-hour" : "Time format: 12-hour");
			break;
		case ActionId::CLOCK_OFFSET_HOURS: {
			theme::step_clock_offset_hours(dir);
			char b[96];
			snprintf(b, sizeof(b), "Clock time: %s (%+d hrs)",
					theme::format_clock_time().c_str(), theme::clock_offset_hours());
			bar_.show_toast(b);
			break;
		}
		case ActionId::CLOCK_OFFSET_MINUTES: {
			theme::step_clock_offset_minutes(dir);
			char b[96];
			snprintf(b, sizeof(b), "Clock time: %s (%+d min)",
					theme::format_clock_time().c_str(), theme::clock_offset_minutes());
			bar_.show_toast(b);
			break;
		}
		case ActionId::CACHE_LIMIT: {
			theme::step_image_cache_limit(dir);
			images::prune_disk_cache();
			const int mb = theme::image_cache_limit_mb();
			bar_.show_toast(mb <= 0 ? "Image disk cache disabled" : ("Image disk cache cap: " + std::to_string(mb) + " MB"));
			break;
		}
		default:
			break;
	}
}

void SettingsScreen::activate() {
	if (index_ < 0 || index_ >= (int)items_.size()) return;
	switch (items_[index_].id) {
		case ActionId::OPEN_ACCOUNT:
			enter_submenu(Submenu::ACCOUNT);
			break;
		case ActionId::OPEN_INTERFACE:
			enter_submenu(Submenu::INTERFACE);
			break;
		case ActionId::OPEN_PLAYBACK:
			enter_submenu(Submenu::PLAYBACK);
			break;
		case ActionId::OPEN_SUBTITLES:
			enter_submenu(Submenu::SUBTITLES);
			break;
		case ActionId::OPEN_SCREENSAVER:
			enter_submenu(Submenu::SCREENSAVER);
			break;
		case ActionId::OPEN_STORAGE:
			enter_submenu(Submenu::STORAGE);
			break;
		case ActionId::BACK_TO_ROOT:
			return_to_root();
			break;
		case ActionId::LANGUAGE:
			preview_lang_ = i18n::current_language_index();
			lang_modal_open_ = true;
			break;
		case ActionId::APP_UPDATES: {
			updater::dismiss_banner();
			const updater::Status ust = updater::status();
			if (ust.state != updater::State::DOWNLOADING &&
				ust.state != updater::State::READY_TO_INSTALL &&
				ust.state != updater::State::AVAILABLE) {
				updater::check_now(true);
			}
			update_modal_open_ = true;
			break;
		}
		case ActionId::SIGN_OUT:
			if (sign_out_armed_ > 0) {
				stremio().logout();
				return;
			}
			sign_out_armed_ = SIGN_OUT_CONFIRM_SECONDS;
			break;
		case ActionId::SPONSORBLOCK:
			if (sponsorblock::enabled()) {
				bar_.show_toast(sponsorblock::set_enabled(false)
						? "SponsorBlock: Off"
						: "Couldn't save SponsorBlock setting");
			} else {
				sponsor_consent_open_ = true;
			}
			break;
		case ActionId::UI_SCALE: {
			const int pct = theme::ui_scale_percent();
			const int next = pct >= theme::UI_SCALE_MAX_PCT ? theme::UI_SCALE_MIN_PCT : pct + theme::UI_SCALE_STEP_PCT;
			theme::set_ui_scale_percent(next);
			fonts_.apply_scale();
			bar_.show_toast("App UI scale: " + std::to_string(theme::ui_scale_percent()) + "%");
			break;
		}
		case ActionId::HOME_SCALE: {
			const int hpct = theme::home_scale_percent();
			const int next = hpct >= theme::HOME_SCALE_MAX_PCT ? theme::HOME_SCALE_MIN_PCT : hpct + theme::HOME_SCALE_STEP_PCT;
			theme::set_home_scale_percent(next);
			bar_.show_toast("Home screen scale: " + std::to_string(theme::home_scale_percent()) + "%");
			break;
		}
		case ActionId::DISPLAY_RES:
			preview_res_ = theme::display_resolution_index();
			res_modal_open_ = true;
			break;
		case ActionId::COLOR_SCHEME:
			preview_scheme_ = theme::color_scheme_index();
			theme_draft_ = theme::active_palette();
			theme_row_ = 0;
			theme_advanced_ = false;
			theme_picker_open_ = false;
			theme_modal_open_ = true;
			break;
		case ActionId::TEXT_COLOR:
			open_text_wheel();
			break;
		case ActionId::PREVIEW_SCREENSAVER:
			screensaver::preview();
			break;
		case ActionId::REFRESH_WALLPAPERS:
			screensaver::refresh_gallery();
			bar_.show_toast("Refreshing wallpaper set");
			break;
		case ActionId::CLEAR_CACHE:
			images::clear_disk_cache();
			bar_.show_toast("Cleared cached poster & thumbnail images from disk");
			break;
		default:
			step_left_right(1);
			break;
	}
}

namespace {
const uint32_t STUDIO_QUICK_SWATCHES[24] = {
	0x051329, 0x0D0B14, 0x09090B, 0x14070C, 0x06140E, 0x101827, 0x1E293B, 0x334155,
	0x006FCD, 0x3B82F6, 0x00E5FF, 0x10B981, 0x00FF66, 0x84CC16, 0xEAB308, 0xF97316,
	0xE50914, 0xF43F5E, 0xFF007F, 0xD946EF, 0x9333EA, 0x6366F1, 0xFFFFFF, 0xEEF4F8
};

uint32_t *theme_slot(theme::CustomPalette &p, int row) {
	switch (row) {
		case 1: return &p.background;
		case 2: return &p.surface;
		case 3: return &p.accent;
		case 4: return &p.elevated;
		case 5: return &p.primary;
		case 6: return &p.secondary;
		case 7: return &p.warning;
		case 8: return &p.error;
		default: return nullptr;
	}
}
} // namespace

void SettingsScreen::update(double dt, uint32_t pressed) {
	if (sponsor_consent_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			sponsor_consent_open_ = false;
		} else if (pressed & platform::BUTTON_ACCEPT) {
			sponsor_consent_open_ = false;
			if (sponsorblock::set_enabled(true)) {
				bar_.show_toast("SponsorBlock enabled");
			} else {
				bar_.show_toast("Couldn't save SponsorBlock consent");
			}
			refresh_items();
		}
		return;
	}
	if (wallpaper_credits_open_) {
		const auto credits = screensaver::wallpaper_credits();
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			wallpaper_credits_open_ = false;
		} else if (pressed & (platform::BUTTON_UP | platform::BUTTON_LEFT)) {
			wallpaper_credit_index_ = std::max(0, wallpaper_credit_index_ - 1);
		} else if (pressed & (platform::BUTTON_DOWN | platform::BUTTON_RIGHT)) {
			wallpaper_credit_index_ = std::min((int)credits.size() - 1, wallpaper_credit_index_ + 1);
		} else if ((pressed & platform::BUTTON_ACCEPT) && !credits.empty()) {
			bar_.show_toast(screensaver::toggle_excluded(credits[wallpaper_credit_index_].page_id)
					? "Wallpaper preference saved" : "Couldn't save wallpaper preference");
		}
		const float list_h = std::min(1080.0f - S(180), S(820)) - S(184);
		wallpaper_credits_scroll_ = ui::follow(wallpaper_credits_scroll_,
				S(8) + wallpaper_credit_index_ * S(96), S(88), list_h, dt);
		return;
	}
	if (update_modal_open_) {
		const updater::Status ust = updater::status();
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			update_modal_open_ = false;
			return;
		}
		if (pressed & platform::BUTTON_TRIANGLE) {
			if (ust.state != updater::State::DOWNLOADING) {
				updater::check_now(true);
				bar_.show_toast("Checking GitHub Releases for updates...");
			}
			return;
		}
		if ((pressed & platform::BUTTON_SQUARE) && ust.state == updater::State::AVAILABLE) {
			updater::skip_latest_version();
			bar_.show_toast("Skipped release v" + ust.latest_version);
			update_modal_open_ = false;
			return;
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			if (ust.state == updater::State::AVAILABLE || (ust.state == updater::State::ERROR && !ust.pkg_url.empty())) {
				updater::start_download();
			} else if (ust.state == updater::State::DOWNLOADING) {
				updater::cancel_download();
				bar_.show_toast("PKG download cancelled");
			} else if (ust.state == updater::State::READY_TO_INSTALL) {
				update_modal_open_ = false;
			} else if (ust.state != updater::State::CHECKING) {
				updater::check_now(true);
			}
			return;
		}
		return;
	}

	if (text_wheel_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			text_wheel_open_ = false;
			return;
		}
		if (pressed & platform::BUTTON_TRIANGLE) {
			theme::set_text_color_index(0, true);
			load_text_hsv();
			bar_.show_toast("Reset App Text Color to Theme Default");
			return;
		}
		if (pressed & platform::BUTTON_UP) {
			studio_control_ = (studio_control_ + 3) % 4;
		}
		if (pressed & platform::BUTTON_DOWN) {
			studio_control_ = (studio_control_ + 1) % 4;
		}
		const int d = (pressed & platform::BUTTON_LEFT) ? -1 : ((pressed & platform::BUTTON_RIGHT) ? 1 : 0);
		if (d != 0) {
			if (studio_control_ == 0) {
				studio_h_ = ((studio_h_ + d * 6) % 360 + 360) % 360;
				apply_text_hsv();
			} else if (studio_control_ == 1) {
				studio_s_ = std::clamp(studio_s_ + d * 4, 0, 100);
				apply_text_hsv();
			} else if (studio_control_ == 2) {
				studio_v_ = std::clamp(studio_v_ + d * 4, 0, 100);
				apply_text_hsv();
			} else if (studio_control_ == 3) {
				studio_swatch_ = (studio_swatch_ + d + 24) % 24;
				const uint32_t sw_hex = STUDIO_QUICK_SWATCHES[studio_swatch_];
				theme::rgb_hex_to_hsv(sw_hex, studio_h_, studio_s_, studio_v_);
				apply_text_hsv();
			}
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			if (studio_control_ == 3) {
				const uint32_t sw_hex = STUDIO_QUICK_SWATCHES[studio_swatch_];
				theme::rgb_hex_to_hsv(sw_hex, studio_h_, studio_s_, studio_v_);
				apply_text_hsv();
				bar_.show_toast("Applied quick text swatch");
			} else {
				text_wheel_open_ = false;
				bar_.show_toast("Applied custom app text color");
			}
		}
		return;
	}

	if (lang_modal_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			lang_modal_open_ = false;
			return;
		}
		const int count = i18n::language_count();
		if (pressed & platform::BUTTON_UP) {
			preview_lang_ = (preview_lang_ - 1 + count) % count;
		}
		if (pressed & platform::BUTTON_DOWN) {
			preview_lang_ = (preview_lang_ + 1) % count;
		}
		if (pressed & platform::BUTTON_L1) {
			preview_lang_ = std::max(0, preview_lang_ - 5);
		}
		if (pressed & platform::BUTTON_R1) {
			preview_lang_ = std::min(count - 1, preview_lang_ + 5);
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			i18n::set_language(preview_lang_);
			lang_modal_open_ = false;
			bar_.show_toast(std::string("Language: ") + i18n::current_language().native_name);
		}
		const float row_h = S(52), row_gap = S(8), list_h = S(420);
		lang_scroll_ = ui::follow(lang_scroll_, preview_lang_ * (row_h + row_gap), row_h, list_h, dt);
		return;
	}

	if (res_modal_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			res_modal_open_ = false;
			return;
		}
		const int count = theme::display_resolution_count();
		if (pressed & platform::BUTTON_UP) {
			preview_res_ = (preview_res_ - 1 + count) % count;
		}
		if (pressed & platform::BUTTON_DOWN) {
			preview_res_ = (preview_res_ + 1) % count;
		}
		if (pressed & platform::BUTTON_L1) {
			preview_res_ = std::max(0, preview_res_ - 5);
		}
		if (pressed & platform::BUTTON_R1) {
			preview_res_ = std::min(count - 1, preview_res_ + 5);
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			theme::set_display_resolution(preview_res_);
			fonts_.apply_scale();
			res_modal_open_ = false;
			bar_.show_toast(std::string("Display resolution: ") + theme::current_display_resolution().label);
		}
		const float row_h = S(52), row_gap = S(8), list_h = S(390);
		res_scroll_ = ui::follow(res_scroll_, preview_res_ * (row_h + row_gap), row_h, list_h, dt);
		return;
	}

	if (theme_modal_open_) {
		if (theme_picker_open_) {
			uint32_t *color = theme_slot(theme_draft_, theme_row_);
			if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
				*color = theme_picker_.original;
				theme_picker_open_ = false;
				release_theme_picker_texture();
				return;
			}
			if (pressed & platform::BUTTON_ACCEPT) {
				theme_picker_open_ = false;
				release_theme_picker_texture();
				return;
			}
			if (pressed & platform::BUTTON_SQUARE) theme_picker_.coarse = !theme_picker_.coarse;
			theme_picker_.move(!!(pressed & platform::BUTTON_RIGHT) - !!(pressed & platform::BUTTON_LEFT),
					!!(pressed & platform::BUTTON_UP) - !!(pressed & platform::BUTTON_DOWN));
			if (pressed & platform::BUTTON_L2) theme_picker_.change_hue(-theme_picker_.step());
			if (pressed & platform::BUTTON_R2) theme_picker_.change_hue(theme_picker_.step());
			if (pressed & platform::BUTTON_L1) theme_picker_.change_hue(-30);
			if (pressed & platform::BUTTON_R1) theme_picker_.change_hue(30);
			if (pressed & platform::BUTTON_TRIANGLE) {
				theme_picker_.reset();
				*color = theme_picker_.original;
				return;
			}
			if (pressed & (platform::DIRECTIONS | platform::BUTTON_L1 | platform::BUTTON_R1 |
						platform::BUTTON_L2 | platform::BUTTON_R2))
				*color = theme_picker_.color();
			return;
		}
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			theme_modal_open_ = false;
			return;
		}
		if (pressed & platform::BUTTON_SQUARE) {
			theme_advanced_ = !theme_advanced_;
			theme_row_ = std::min(theme_row_, theme_advanced_ ? 8 : 3);
		}
		if (pressed & platform::BUTTON_TRIANGLE) theme_draft_ = theme::palette_for_scheme(preview_scheme_);
		if (pressed & platform::BUTTON_UP) theme_row_ = std::max(0, theme_row_ - 1);
		if (pressed & platform::BUTTON_DOWN) theme_row_ = std::min(theme_advanced_ ? 8 : 3, theme_row_ + 1);
		const int direction = (pressed & platform::BUTTON_RIGHT) ? 1 :
				(pressed & platform::BUTTON_LEFT) ? -1 : 0;
		if (direction && theme_row_ == 0) {
			preview_scheme_ = (preview_scheme_ + direction + theme::color_scheme_count()) % theme::color_scheme_count();
			theme_draft_ = theme::palette_for_scheme(preview_scheme_);
		}
		if ((pressed & platform::BUTTON_ACCEPT) && theme_row_ > 0) {
			theme_picker_.open(*theme_slot(theme_draft_, theme_row_));
			theme_picker_open_ = true;
		}
		if (pressed & platform::BUTTON_R2) {
			if (!theme::palette_is_readable(theme_draft_)) {
				bar_.show_toast("Adjust colors: text and focus need more contrast");
			} else if (!theme::apply_palette(preview_scheme_, theme_draft_)) {
				bar_.show_toast("Couldn't save theme");
			} else {
				theme_modal_open_ = false;
				bar_.show_toast("Custom theme applied");
			}
		}
		return;
	}

	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;
	if (on_bar_) {
		if (bar_.handle_focused(pressed, fonts_, navigator_)) return;
		if (pressed & platform::BUTTON_UP) on_bar_ = false;
	} else {
		if (submenu_ != Submenu::ROOT && (pressed & platform::BUTTON_BACK)) {
			return_to_root();
			return;
		}
		if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - 1);
		if (pressed & platform::BUTTON_DOWN) {
			if (index_ + 1 < (int)items_.size()) {
				index_++;
			} else {
				on_bar_ = true;
			}
		}
		if (pressed & platform::BUTTON_LEFT) step_left_right(-1);
		if (pressed & platform::BUTTON_RIGHT) step_left_right(1);
		if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) sign_out_armed_ = 0;
		if (pressed & platform::BUTTON_ACCEPT) activate();
	}
	if (sign_out_armed_ > 0) sign_out_armed_ -= (float)dt;
	refresh_items();
	for (int i = 0; i < (int)items_.size(); i++) {
		items_[i].focus = ui::approach(items_[i].focus, (!on_bar_ && i == index_) ? 1.0f : 0.0f, dt);
	}
	bar_.update(dt, on_bar_);
}

void SettingsScreen::draw(Renderer &r) {
	const bool is_root = (submenu_ == Submenu::ROOT);
	const float W = 1920.0f;
	const float item_w = ui::layout::fit_width(MARGIN_X, is_root ? S(1600) : S(1040), W - MARGIN_X);
	const float item_h = is_root ? S(76) : S(58);
	const float item_gap = S(8);
	const float items_top = S(138);

	if (is_root) {
		r.text(fonts_.page_header, "Settings", MARGIN_X, S(82), theme::BASE_CONTENT);
	} else {
		const std::string crumb = std::string("Settings   \xE2\x80\xBA   ") + submenu_title((int)submenu_);
		r.text(fonts_.page_header, fonts_.page_header.ellipsize(crumb, W - 2 * MARGIN_X),
				MARGIN_X, S(82), theme::BASE_CONTENT);
	}

	const float list_h = tabs::CONTENT_BOTTOM - items_top - S(70);
	if (!items_.empty()) {
		scroll_ = ui::follow(scroll_, index_ * (item_h + item_gap), item_h, list_h, 0.016);
	}
	const float R = theme::RADIUS_FIELD;
	for (int i = 0; i < (int)items_.size(); i++) {
		const Item &item = items_[i];
		const float y = items_top + i * (item_h + item_gap) - scroll_;
		if (y < items_top - S(10) || y + item_h > items_top + list_h + S(4)) continue;

		const Color tone = item.danger ? theme::ERROR : (item.back_row ? theme::ACCENT : theme::PRIMARY);
		ui::begin_focus(r, MARGIN_X, y, item_w, item_h, R, item.focus, 1.025f, tone);
		const Color row_bg = item.danger
				? mix(theme::BASE_200, theme::ERROR, 0.22f)
				: (item.back_row ? mix(theme::BASE_200, theme::BASE_300, 0.45f) : theme::BASE_200);
		ui::glass_panel(r, MARGIN_X, y, item_w, item_h, R, row_bg, 0.90f,
				item.danger ? theme::ERROR : (item.back_row ? theme::ACCENT : theme::BASE_300));

		const float label_x = MARGIN_X + S(28);
		const float content_right = MARGIN_X + item_w - S(28);
		float extra_right_space = 0;
		if (item.slider) extra_right_space = S(250);
		else if (item.swatches) extra_right_space = S(130);
		else if (item.text_swatch) extra_right_space = S(45);
		else if (item.aspect_badge) extra_right_space = S(90);
		const float max_label_w = is_root ? S(400) : (item_w * 0.52f);
		const float min_value_w = std::min(S(120), std::max(0.0f,
				content_right - label_x - S(24) - extra_right_space));
		const float label_budget = std::max(0.0f,
				content_right - label_x - S(24) - extra_right_space - min_value_w);
		const std::string label = fonts_.card_title.ellipsize(item.label, std::min(max_label_w, label_budget));
		r.text(fonts_.card_title, label, label_x, is_root ? y + S(30) : y + item_h / 2 + S(8),
				item.danger ? theme::ERROR : (item.back_row ? theme::ACCENT : theme::BASE_CONTENT));
		if (is_root && !item.subtitle.empty()) {
			r.text(fonts_.small, fonts_.small.ellipsize(item.subtitle, std::min(max_label_w, label_budget)),
					label_x, y + S(57), theme::BASE_CONTENT_MUTED);
		}

		const float label_end_x = label_x + fonts_.card_title.measure(label);
		const float val_max_w = std::max(0.0f,
				content_right - extra_right_space - label_end_x - S(24));
		const std::string ellip_val = fonts_.body.ellipsize(item.value, val_max_w);
		const float vw = fonts_.body.measure(ellip_val);
		const float vx = MARGIN_X + item_w - S(28) - vw;
		r.text(fonts_.body, ellip_val, vx, y + item_h / 2 + S(8),
				item.back_row ? theme::ACCENT : theme::BASE_CONTENT_MUTED);

		if (item.slider) {
			const float bar_w = S(220), bar_h = S(10);
			const float bar_x = vx - S(24) - bar_w;
			const float bar_y = y + (item_h - bar_h) / 2;
			ui::progress(r, bar_x, bar_y, bar_w, bar_h, item.slider_progress);
			const float knob_r = S(8);
			const float knob_cx = bar_x + item.slider_progress * bar_w;
			r.rounded_rect(knob_cx - knob_r, y + item_h / 2 - knob_r, knob_r * 2, knob_r * 2, knob_r, theme::PRIMARY_CONTENT);
		} else if (item.swatches) {
			const Color sw[4] = { theme::PRIMARY, theme::SECONDARY, theme::ACCENT, theme::BASE_300 };
			const float dot = S(18), gap = S(8);
			float sx = vx - S(20) - (4 * dot + 3 * gap);
			const float sy = y + (item_h - dot) / 2;
			for (int k = 0; k < 4; k++) {
				r.rounded_rect(sx, sy, dot, dot, dot / 2, sw[k]);
				sx += dot + gap;
			}
		} else if (item.text_swatch) {
			const float dot = S(20);
			const float sx = vx - S(18) - dot;
			const float sy = y + (item_h - dot) / 2;
			r.rounded_rect(sx - S(2), sy - S(2), dot + S(4), dot + S(4), (dot + S(4)) / 2, theme::BASE_300);
			r.rounded_rect(sx, sy, dot, dot, dot / 2, theme::BASE_CONTENT);
		} else if (item.aspect_badge) {
			const theme::DisplayResolution &d = theme::current_display_resolution();
			const float bw = ui::badge_width(fonts_.small, d.aspect_tag);
			ui::badge(r, fonts_.small, d.aspect_tag, vx - S(16) - bw, y + (item_h - ui::badge_height(fonts_.small)) / 2,
					theme::ACCENT.with_alpha(0.22f), theme::ACCENT);
		}
		ui::end_focus(r, MARGIN_X, y, item_w, item_h, R, item.focus);
	}

	const float info_y = tabs::CONTENT_BOTTOM - S(30);
	const std::string version = std::string("Stremio PS4 v") + APP_VERSION;
	const float hints_x = MARGIN_X + S(260);
	const float max_version_w = std::max(S(120), hints_x - MARGIN_X - S(20));
	r.text(fonts_.body, fonts_.body.ellipsize(version, max_version_w),
			MARGIN_X, info_y, theme::BASE_CONTENT_MUTED);

	if (!on_bar_) {
		std::vector<ui::Hint> hints;
		if (is_root) {
			hints = { { "\xE2\x96\xB2 \xE2\x96\xBC", "Select Category" }, { "\xC3\x97", "Open Submenu" } };
		} else {
			hints = { { "\xE2\x97\x80 \xE2\x96\xB6", "Adjust Setting" }, { "\xC3\x97", "Toggle / Select" }, { "\xE2\x97\x8B", "Back to Categories" } };
		}
		if (hints_x + ui::hints_width(fonts_.small, hints) <= W - MARGIN_X) {
			ui::hints(r, fonts_.small, hints, hints_x, info_y);
		}
	}

	bar_.draw(r, fonts_);
	if (theme_modal_open_) {
		draw_theme_modal(r);
	}
	if (text_wheel_open_) {
		draw_text_wheel_modal(r);
	}
	if (res_modal_open_) {
		draw_resolution_modal(r);
	}
	if (lang_modal_open_) {
		draw_language_modal(r);
	}
	if (update_modal_open_) {
		draw_update_modal(r);
	}
	if (wallpaper_credits_open_) {
		draw_wallpaper_credits(r);
	}
	if (sponsor_consent_open_) {
		draw_sponsor_consent(r);
	}
}

void SettingsScreen::draw_sponsor_consent(Renderer &r) {
	const float W = 1920.0f, H = 1080.0f;
	r.rect(0, 0, W, H, rgb(0x000000, 0.82f));

	const float modal_w = S(1120), modal_h = S(700);
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	ui::glass_panel(r, mx, my, modal_w, modal_h, theme::RADIUS_BOX,
			theme::BASE_200, 0.98f, theme::WARNING);
	ui::badge(r, fonts_.small, "OPTIONAL \xC2\xB7 OFF BY DEFAULT",
			mx + S(36), my + S(28), theme::WARNING, theme::BASE_100);
	r.text(fonts_.page_header, "Enable SponsorBlock?", mx + S(36), my + S(94), theme::BASE_CONTENT);

	const float tx = mx + S(40);
	r.text(fonts_.body, "When enabled, this app sends the YouTube video ID to the official SponsorBlock API",
			tx, my + S(152), theme::BASE_CONTENT);
	r.text(fonts_.body, "(sponsor.ajay.app) to retrieve community-reported sponsor timestamps.",
			tx, my + S(184), theme::BASE_CONTENT);
	r.text(fonts_.body, "The service also receives your IP address and normal connection metadata.",
			tx, my + S(232), theme::BASE_CONTENT);
	r.text(fonts_.body, "No Stremio account, video title, or playback position is sent. Requests use HTTPS",
			tx, my + S(264), theme::BASE_CONTENT);
	r.text(fonts_.body, "with certificate validation and redirects disabled. Errors never interrupt playback.",
			tx, my + S(296), theme::BASE_CONTENT);
	r.text(fonts_.small, "Turning it off cancels queued lookups; a request already in progress cannot be recalled.",
			tx, my + S(340), theme::BASE_CONTENT_MUTED);
	r.text(fonts_.small, "No SponsorBlock request is made unless you allow it. You can turn it off at any time.",
			tx, my + S(368), theme::BASE_CONTENT_MUTED);
	r.text(fonts_.small, "Attribution: Uses SponsorBlock data from https://sponsor.ajay.app/",
			tx, my + S(408), theme::BASE_CONTENT);
	r.text(fonts_.small, "SponsorBlock API/database license: CC BY-NC-SA 4.0",
			tx, my + S(436), theme::BASE_CONTENT);
	r.text(fonts_.small, fonts_.small.ellipsize(
			"https://creativecommons.org/licenses/by-nc-sa/4.0/", modal_w - S(80)),
			tx, my + S(464), theme::ACCENT);
	r.text(fonts_.small, fonts_.small.ellipsize(
			"License and terms: https://github.com/ajayyy/SponsorBlock/wiki/Database-and-API-License",
			modal_w - S(80)), tx, my + S(492), theme::ACCENT);
	r.text(fonts_.small, "Only an API integration is included; SponsorBlock code and its database are not bundled.",
			tx, my + S(524), theme::BASE_CONTENT_MUTED);
	ui::hints(r, fonts_.small,
			{ { "\xC3\x97", "Allow and Enable" }, { "\xE2\x97\x8B", "Cancel" } },
			mx + S(36), my + modal_h - S(24));
}

void SettingsScreen::draw_wallpaper_credits(Renderer &r) {
	const float W = 1920.0f, H = 1080.0f;
	r.rect(0, 0, W, H, rgb(0x000000, 0.78f));
	const float modal_w = std::min(W - S(240), S(1380)), modal_h = std::min(H - S(180), S(820));
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	const float R = theme::RADIUS_BOX;
	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.97f, theme::PRIMARY);
	r.text(fonts_.page_header, "Wallpaper credits", mx + S(36), my + S(62), theme::BASE_CONTENT);
	r.text(fonts_.small, "Attribution and licenses; most images are cropped to fill the screen",
			mx + S(36), my + S(94), theme::BASE_CONTENT_MUTED);

	const std::vector<screensaver::WallpaperCredit> credits = screensaver::wallpaper_credits();
	const float list_x = mx + S(28), list_y = my + S(120);
	const float list_w = modal_w - S(56), list_h = modal_h - S(184);
	const float row_h = S(88), row_gap = S(8);
	const float max_scroll = std::max(0.0f, (float)credits.size() * (row_h + row_gap) - list_h);
	wallpaper_credits_scroll_ = std::clamp(wallpaper_credits_scroll_, 0.0f, max_scroll);
	r.rounded_rect(list_x, list_y, list_w, list_h, theme::RADIUS_FIELD, theme::BASE_100);
	if (credits.empty()) {
		r.text(fonts_.body, "No wallpaper credits saved yet.", list_x + S(24), list_y + S(48), theme::BASE_CONTENT_MUTED);
	} else {
		for (size_t i = 0; i < credits.size(); ++i) {
			const screensaver::WallpaperCredit &credit = credits[i];
			const float y = list_y + S(8) + i * (row_h + row_gap) - wallpaper_credits_scroll_;
			if (y < list_y || y + row_h > list_y + list_h) continue;
			ui::glass_panel(r, list_x + S(8), y, list_w - S(16), row_h,
					theme::RADIUS_FIELD, theme::BASE_200, 0.92f,
					(int)i == wallpaper_credit_index_ ? theme::PRIMARY : theme::BASE_300);
			const std::string title = std::string(credit.excluded ? "[Excluded] " : "[Included] ") +
					credit.category + ": " + credit.title + "  -  " + credit.author;
			const std::string license = credit.license +
					(credit.license_url.empty() ? "" : "  \xC2\xB7  " + credit.license_url);
			r.text(fonts_.body, fonts_.body.ellipsize(title, list_w - S(48)),
					list_x + S(24), y + S(30), theme::BASE_CONTENT);
			r.text(fonts_.small, fonts_.small.ellipsize(license, list_w - S(48)),
					list_x + S(24), y + S(55), theme::ACCENT);
			r.text(fonts_.small, fonts_.small.ellipsize(credit.source_url, list_w - S(48)),
					list_x + S(24), y + S(77), theme::BASE_CONTENT_MUTED);
		}
	}
	ui::hints(r, fonts_.small,
			{ { "\xE2\x96\xb2 \xE2\x96\xbc", "Select" }, { "\xC3\x97", "Include / exclude" },
			  { "\xE2\x97\x8B", "Close" } },
			mx + S(36), my + modal_h - S(24));
}

void SettingsScreen::draw_resolution_modal(Renderer &r) {
	const float W = 1920.0f, H = 1080.0f;
	r.rect(0, 0, W, H, rgb(0x000000, 0.78f));

	const float modal_w = S(1040), modal_h = S(620);
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.95f, theme::PRIMARY);

	ui::badge(r, fonts_.small, "DISPLAY RESOLUTION & ASPECT RATIO SCALER", mx + S(36), my + S(26), theme::PRIMARY, theme::PRIMARY_CONTENT);
	r.text(fonts_.card_title, "Select Screen Resolution & Aspect Ratio", mx + S(36), my + S(80), theme::BASE_CONTENT);

	const int count = theme::display_resolution_count();
	char count_buf[32];
	snprintf(count_buf, sizeof(count_buf), "%d of %d", preview_res_ + 1, count);
	r.text(fonts_.body, count_buf, mx + modal_w - S(36) - fonts_.body.measure(count_buf), my + S(80), theme::BASE_CONTENT_MUTED);

	// Left column: scrollable list of all 19 common resolutions
	const float list_x = mx + S(36), list_y = my + S(108);
	const float list_w = S(580), list_h = S(420);
	const float row_h = S(52), row_gap = S(8);
	r.rounded_rect(list_x, list_y, list_w, list_h, theme::RADIUS_FIELD, theme::BASE_100);

	for (int i = 0; i < count; i++) {
		const float ry = list_y + S(10) + i * (row_h + row_gap) - res_scroll_;
		if (ry + row_h < list_y || ry > list_y + list_h) continue;
		const bool is_sel = (i == preview_res_);
		const bool is_active = (i == theme::display_resolution_index());
		const theme::DisplayResolution &d = theme::display_resolution(i);

		const float rx = list_x + S(10), rw = list_w - S(20);
		r.rounded_rect(rx, ry, rw, row_h, S(10), is_sel ? theme::PRIMARY : (is_active ? theme::BASE_300 : theme::BASE_200));
		if (is_active) {
			ui::status(r, rx + S(20), ry + row_h / 2, is_sel ? theme::PRIMARY_CONTENT : theme::ACCENT);
		}
		const float tx = rx + (is_active ? S(38) : S(18));
		const float label_w = std::max(S(80), rx + rw - S(14) - ui::badge_width(fonts_.small, d.aspect_tag) - tx - S(12));
		r.text(fonts_.body, fonts_.body.ellipsize(d.label, label_w),
				tx, ry + row_h / 2 + S(7), is_sel ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);

		const float bw = ui::badge_width(fonts_.small, d.aspect_tag);
		ui::badge(r, fonts_.small, d.aspect_tag, rx + rw - S(14) - bw, ry + (row_h - ui::badge_height(fonts_.small)) / 2,
				is_sel ? theme::BASE_100.with_alpha(0.35f) : theme::BASE_300,
				is_sel ? theme::PRIMARY_CONTENT : theme::ACCENT);
	}

	// Right column: live aspect ratio & viewport preview diagram
	const float prev_x = list_x + list_w + S(24), prev_y = list_y;
	const float prev_w = modal_w - S(72) - list_w - S(24), prev_h = list_h;
	r.rounded_rect(prev_x, prev_y, prev_w, prev_h, theme::RADIUS_FIELD, theme::BASE_100);

	const theme::DisplayResolution &sel = theme::display_resolution(preview_res_);
	r.text(fonts_.card_title, sel.aspect_tag + std::string(" Viewport Preview"), prev_x + S(24), prev_y + S(42), theme::BASE_CONTENT);

	// Outer 16:9 reference frame
	const float outer_w = prev_w - S(48), outer_h = outer_w * (9.0f / 16.0f);
	const float outer_x = prev_x + S(24), outer_y = prev_y + S(68);
	r.rounded_rect(outer_x, outer_y, outer_w, outer_h, S(8), rgb(0x000000));

	// Scaled active viewport inside outer frame
	float bvx = 0, bvy = 0, bvw = outer_w, bvh = outer_h;
	const float canvas_aspect = 16.0f / 9.0f;
	if (sel.aspect <= canvas_aspect) {
		bvh = outer_h * sel.safe_scale;
		bvw = bvh * sel.aspect;
	} else {
		bvw = outer_w * sel.safe_scale;
		bvh = bvw / sel.aspect;
	}
	bvx = outer_x + (outer_w - bvw) * 0.5f;
	bvy = outer_y + (outer_h - bvh) * 0.5f;
	r.rounded_rect(bvx - S(2), bvy - S(2), bvw + S(4), bvh + S(4), S(6), theme::ACCENT);
	r.rounded_rect(bvx, bvy, bvw, bvh, S(5), theme::BASE_200);

	char dim_buf[64];
	snprintf(dim_buf, sizeof(dim_buf), "%dx%d (%s)", sel.width, sel.height, sel.aspect_tag);
	r.text(fonts_.body, dim_buf, bvx + (bvw - fonts_.body.measure(dim_buf)) / 2, bvy + bvh / 2 + S(6), theme::BASE_CONTENT);

	// Details under preview box
	const float info_top = outer_y + outer_h + S(32);
	char scale_buf[96];
	snprintf(scale_buf, sizeof(scale_buf), "Safe Area: %d%%   \xC2\xB7   UI Adaptation: %d%%",
			(int)(sel.safe_scale * 100 + 0.5f), (int)(sel.ui_factor * 100 + 0.5f));
	r.text(fonts_.small, scale_buf, prev_x + S(24), info_top, theme::ACCENT);
	r.text(fonts_.small, "Aligns all UI screens, menus, subtitles, and", prev_x + S(24), info_top + S(32), theme::BASE_CONTENT_MUTED);
	r.text(fonts_.small, "video aspect ratio to fit your screen cleanly.", prev_x + S(24), info_top + S(54), theme::BASE_CONTENT_MUTED);

	ui::hints(r, fonts_.small,
			{ { "\xE2\x96\xB2 \xE2\x96\xBC", "Select Resolution" }, { "L1/R1", "Page" }, { "\xC3\x97", "Apply" }, { "\xE2\x97\x8B", "Close" } },
			mx + S(36), my + modal_h - S(24));
}

void SettingsScreen::draw_language_modal(Renderer &r) {
	const float W = 1920.0f, H = 1080.0f;
	r.rect(0, 0, W, H, rgb(0x000000, 0.78f));

	const float modal_w = S(1140), modal_h = S(660);
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.95f, theme::PRIMARY);

	ui::badge(r, fonts_.small, "MULTILINGUAL LOCALIZATION", mx + S(36), my + S(26), theme::PRIMARY, theme::PRIMARY_CONTENT);
	r.text(fonts_.card_title, "Select App Language & UI Translations", mx + S(36), my + S(80), theme::BASE_CONTENT);

	const int count = i18n::language_count();
	char count_buf[32];
	snprintf(count_buf, sizeof(count_buf), "%d of %d", preview_lang_ + 1, count);
	r.text(fonts_.body, count_buf, mx + modal_w - S(36) - fonts_.body.measure(count_buf), my + S(80), theme::BASE_CONTENT_MUTED);

	// Left column: scrollable list of 28 native languages
	const float list_x = mx + S(36), list_y = my + S(108);
	const float list_w = S(620), list_h = S(460);
	const float row_h = S(52), row_gap = S(8);
	r.rounded_rect(list_x, list_y, list_w, list_h, theme::RADIUS_FIELD, theme::BASE_100);

	for (int i = 0; i < count; i++) {
		const float ry = list_y + S(10) + i * (row_h + row_gap) - lang_scroll_;
		if (ry + row_h < list_y || ry > list_y + list_h) continue;
		const bool is_sel = (i == preview_lang_);
		const bool is_active = (i == i18n::current_language_index());
		const auto &lang = i18n::language_def(i);

		const float rx = list_x + S(10), rw = list_w - S(20);
		r.rounded_rect(rx, ry, rw, row_h, S(10), is_sel ? theme::PRIMARY : (is_active ? theme::BASE_300 : theme::BASE_200));
		if (is_active) {
			ui::status(r, rx + S(20), ry + row_h / 2, is_sel ? theme::PRIMARY_CONTENT : theme::ACCENT);
		}
		const float tx = rx + (is_active ? S(38) : S(18));
		r.text(fonts_.body, lang.native_name, tx, ry + row_h / 2 + S(7), is_sel ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);

		// English subtitle and code badge
		const std::string tag = std::string(lang.english_name) + "  [" + lang.code + "]";
		const float bw = ui::badge_width(fonts_.small, tag);
		ui::badge(r, fonts_.small, tag, rx + rw - S(14) - bw, ry + (row_h - ui::badge_height(fonts_.small)) / 2,
				is_sel ? theme::BASE_100.with_alpha(0.35f) : theme::BASE_300,
				is_sel ? theme::PRIMARY_CONTENT : theme::ACCENT);
	}

	// Right column: Live translation preview card
	const float prev_x = list_x + list_w + S(24), prev_y = list_y;
	const float prev_w = modal_w - S(72) - list_w - S(24), prev_h = list_h;
	r.rounded_rect(prev_x, prev_y, prev_w, prev_h, theme::RADIUS_FIELD, theme::BASE_100);

	const auto &sel = i18n::language_def(preview_lang_);
	r.text(fonts_.card_title, std::string(sel.native_name), prev_x + S(24), prev_y + S(42), theme::BASE_CONTENT);
	r.text(fonts_.small, std::string("ISO: ") + sel.code + "  \xC2\xB7  " + sel.english_name, prev_x + S(24), prev_y + S(68), theme::ACCENT);

	// Sample UI labels card showing live translations for preview_lang_
	const float card_y = prev_y + S(92);
	const float card_w = prev_w - S(48);
	r.rounded_rect(prev_x + S(24), card_y, card_w, S(268), S(10), theme::BASE_200);

	const std::string t_home = i18n::t_for_lang(preview_lang_, i18n::StringId::TAB_HOME);
	const std::string t_disc = i18n::t_for_lang(preview_lang_, i18n::StringId::TAB_DISCOVER);
	const std::string t_lib  = i18n::t_for_lang(preview_lang_, i18n::StringId::TAB_LIBRARY);
	const std::string t_srch = i18n::t_for_lang(preview_lang_, i18n::StringId::TAB_SEARCH);
	const std::string t_cont = i18n::t_for_lang(preview_lang_, i18n::StringId::CONTINUE_WATCHING);
	const std::string t_rec  = i18n::t_for_lang(preview_lang_, i18n::StringId::YOU_MIGHT_ALSO_ENJOY);
	const std::string t_wake = i18n::t_for_lang(preview_lang_, i18n::StringId::WAKE_HINT);

	const float c1_w = std::min(S(150), fonts_.small.measure(t_home) + S(36));
	r.rounded_rect(prev_x + S(38), card_y + S(20), c1_w, S(36), S(18), theme::PRIMARY);
	r.text(fonts_.small, t_home, prev_x + S(38) + (c1_w - fonts_.small.measure(t_home)) * 0.5f, card_y + S(43), theme::PRIMARY_CONTENT);

	const float c2_x = prev_x + S(48) + c1_w;
	const float c2_w = std::min(S(170), fonts_.small.measure(t_lib) + S(36));
	r.rounded_rect(c2_x, card_y + S(20), c2_w, S(36), S(18), theme::BASE_300);
	r.text(fonts_.small, t_lib, c2_x + (c2_w - fonts_.small.measure(t_lib)) * 0.5f, card_y + S(43), theme::BASE_CONTENT);

	r.text(fonts_.body, fonts_.body.ellipsize(t_disc + "  \xC2\xB7  " + t_srch, card_w - S(32)), prev_x + S(38), card_y + S(92), theme::BASE_CONTENT);
	r.text(fonts_.small, fonts_.small.ellipsize(t_cont, card_w - S(32)), prev_x + S(38), card_y + S(128), theme::ACCENT);
	r.text(fonts_.small, fonts_.small.ellipsize(t_rec, card_w - S(32)), prev_x + S(38), card_y + S(160), theme::BASE_CONTENT_MUTED);
	r.text(fonts_.small, fonts_.small.ellipsize(t_wake, card_w - S(32)), prev_x + S(38), card_y + S(194), theme::BASE_CONTENT_MUTED);
	r.text(fonts_.small, "\xC3\x97 " + std::string(i18n::t_for_lang(preview_lang_, i18n::StringId::CONFIRM)), prev_x + S(38), card_y + S(234), theme::PRIMARY);

	ui::hints(r, fonts_.small,
			{ { "\xE2\x96\xB2 \xE2\x96\xBC", "Select" }, { "L1/R1", "Page \xC2\xB1" "5" }, { "\xC3\x97", "Confirm" }, { "\xE2\x97\x8B", "Close" } },
			mx + S(36), my + modal_h - S(24));
}

void SettingsScreen::draw_theme_modal(Renderer &r) {
	const float W = 1920.0f, H = 1080.0f;
	r.rect(0, 0, W, H, rgb(0x000000, 0.78f));
	const float unit = std::min(theme::ui_scale(), 1.0f);
	const auto U = [unit](float n) { return n * unit; };
	const float modal_w = U(1600), modal_h = U(760);
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	ui::glass_panel(r, mx, my, modal_w, modal_h, theme::RADIUS_BOX, theme::BASE_200, 0.98f, theme::PRIMARY);
	r.text(fonts_.card_title, "Theme studio", mx + U(32), my + U(54), theme::BASE_CONTENT);
	r.text(fonts_.small, "Start with a preset, then tune colors. Changes are not saved until Apply.",
			mx + U(32), my + U(80), theme::BASE_CONTENT_MUTED);
	const char *const labels[] = { "Preset", "Background", "Surface", "Accent", "Elevated",
			"Primary / focus", "Secondary", "Warning", "Error" };
	const int rows = theme_advanced_ ? 9 : 4;
	const float row_x = mx + U(32), row_w = U(590), row_h = U(51), row_gap = U(5);
	for (int i = 0; !theme_picker_open_ && i < rows; ++i) {
		const float y = my + U(104) + i * (row_h + row_gap);
		r.rounded_rect(row_x, y, row_w, row_h, U(8), i == theme_row_ ? theme::BASE_300 : theme::BASE_100);
		if (i == theme_row_) r.rounded_rect(row_x, y, U(5), row_h, U(2), theme::PRIMARY);
		r.text(fonts_.small, labels[i], row_x + U(16), y + U(32), theme::BASE_CONTENT);
		if (i == 0) {
			r.text(fonts_.small, theme::color_scheme_name(preview_scheme_), row_x + U(230), y + U(32), theme::BASE_CONTENT);
		} else {
			const uint32_t *color = theme_slot(theme_draft_, i);
			char value[16];
			snprintf(value, sizeof(value), "#%06X", (unsigned)*color);
			r.rounded_rect(row_x + U(230), y + U(9), U(34), U(32), U(5), rgb(*color));
			r.text(fonts_.small, value, row_x + U(280), y + U(32), theme::BASE_CONTENT);
		}
	}
	if (theme_picker_open_) {
		const int side = 256;
		if (theme_picker_texture_h_ != theme_picker_.h) {
			if (theme_picker_texture_.valid()) glDeleteTextures(1, &theme_picker_texture_.id);
			theme_picker_texture_ = Texture{};
			theme_picker_texture_h_ = theme_picker_.h;
			try {
				std::vector<uint8_t> pixels(side * side * 4);
				const uint32_t pure = theme::hsv_to_rgb_hex(theme_picker_.h, 100, 100);
				const int components[] = { (int)((pure >> 16) & 255), (int)((pure >> 8) & 255), (int)(pure & 255) };
				for (int y = 0; y < side; ++y) {
					for (int x = 0; x < side; ++x) {
						const size_t pos = (size_t)(y * side + x) * 4;
						for (int c = 0; c < 3; ++c) {
							const int saturated = 255 * (255 - x) + components[c] * x;
							pixels[pos + c] = (uint8_t)((saturated * (255 - y) + 32512) / 65025);
						}
						pixels[pos + 3] = 255;
					}
				}
				theme_picker_texture_ = make_texture(side, side, pixels.data());
			} catch (const std::bad_alloc &) {
				platform::log("theme: insufficient memory for picker texture");
			}
			if (!theme_picker_texture_.valid()) platform::log("theme: unable to create picker texture");
		}
		if (!theme_hue_texture_attempted_) {
			theme_hue_texture_attempted_ = true;
			try {
				std::vector<uint8_t> pixels(360 * 4);
				for (int h = 0; h < 360; ++h) {
					const uint32_t color = theme::hsv_to_rgb_hex(h, 100, 100);
					pixels[h * 4] = (uint8_t)(color >> 16);
					pixels[h * 4 + 1] = (uint8_t)(color >> 8);
					pixels[h * 4 + 2] = (uint8_t)color;
					pixels[h * 4 + 3] = 255;
				}
				theme_hue_texture_ = make_texture(1, 360, pixels.data());
			} catch (const std::bad_alloc &) {
				platform::log("theme: insufficient memory for hue texture");
			}
			if (!theme_hue_texture_.valid()) platform::log("theme: unable to create hue texture");
		}
		const float sx = row_x + U(12), sy = my + U(130), size = U(360);
		r.text(fonts_.small, labels[theme_row_], sx, my + U(120), theme::BASE_CONTENT);
		if (theme_picker_texture_.valid()) r.image(theme_picker_texture_, sx, sy, size, size);
		else r.text(fonts_.small, "Picker unavailable", sx, sy + U(40), theme::ERROR);
		const float cx = sx + size * theme_picker_.s / 100.0f;
		const float cy = sy + size * (100 - theme_picker_.v) / 100.0f;
		r.rounded_rect(cx - U(10), cy - U(10), U(20), U(20), U(10), rgb(0xFFFFFF));
		r.rounded_rect(cx - U(7), cy - U(7), U(14), U(14), U(7), rgb(0x000000));
		r.rounded_rect(cx - U(4), cy - U(4), U(8), U(8), U(4),
				rgb(*theme_slot(theme_draft_, theme_row_)));
		const float hx = sx + size + U(25), hw = U(30);
		if (theme_hue_texture_.valid()) r.image(theme_hue_texture_, hx, sy, hw, size);
		const float hy = sy + size * theme_picker_.h / 359.0f;
		r.rect(hx - U(4), hy - U(2), hw + U(8), U(4), rgb(0xFFFFFF));
		char values[128];
		snprintf(values, sizeof(values), "#%06X   H %d   S %d%%   V %d%%",
				(unsigned)*theme_slot(theme_draft_, theme_row_), theme_picker_.h,
				theme_picker_.s, theme_picker_.v);
		r.text(fonts_.small, values, sx, sy + size + U(34), theme::BASE_CONTENT);
		r.text(fonts_.small, theme_picker_.coarse ? "Coarse: 5 steps" : "Fine: 1 step",
				sx, sy + size + U(61), theme::BASE_CONTENT_MUTED);
	}
	const theme::SchemePreview p = theme::palette_preview(preview_scheme_, theme_draft_);
	const float x = mx + U(660), y = my + U(104), w = U(908), h = U(505);
	r.rounded_rect(x, y, w, h, U(10), p.base_100);
	r.text(fonts_.body, "Home", x + U(26), y + U(42), p.base_content);
	r.rounded_rect(x + U(24), y + U(58), U(245), U(160), U(8), p.primary);
	r.rounded_rect(x + U(29), y + U(63), U(235), U(150), U(6), p.base_200);
	r.text(fonts_.small, "Selected card", x + U(45), y + U(196), p.base_content);
	r.text(fonts_.body, "Details", x + U(310), y + U(42), p.base_content);
	r.rounded_rect(x + U(310), y + U(58), U(555), U(160), U(8), p.base_200);
	r.text(fonts_.small, "Title and description", x + U(330), y + U(96), p.base_content);
	r.rounded_rect(x + U(330), y + U(120), U(130), U(50), U(8), p.primary);
	r.text(fonts_.small, "PLAY", x + U(360), y + U(153), p.primary_content);
	r.text(fonts_.body, "Player controls", x + U(26), y + U(274), p.base_content);
	r.rounded_rect(x + U(24), y + U(292), U(840), U(110), U(8), p.base_200);
	r.rounded_rect(x + U(50), y + U(326), U(600), U(10), U(5), p.base_300);
	r.rounded_rect(x + U(50), y + U(326), U(330), U(10), U(5), p.primary);
	r.rounded_rect(x + U(680), y + U(310), U(150), U(42), U(8), p.accent);
	r.text(fonts_.small, "FOCUS", x + U(705), y + U(338), p.accent_content);
	const bool safe = theme::palette_is_readable(theme_draft_);
	double min_text = 21.0, min_control = 21.0;
	const uint32_t backgrounds[] = { theme_draft_.background, theme_draft_.surface, theme_draft_.elevated };
	const uint32_t controls[] = { theme_draft_.primary, theme_draft_.secondary, theme_draft_.accent,
			theme_draft_.warning, theme_draft_.error };
	for (uint32_t background : backgrounds) {
		min_text = std::min(min_text, color_contrast::ratio(0xFFFFFF, background));
		for (uint32_t control : controls)
			min_control = std::min(min_control, color_contrast::ratio(control, background));
	}
	char contrast[128];
	snprintf(contrast, sizeof(contrast), "Text %.1f / 4.5   Focus %.1f / 3.0   %s",
			min_text, min_control, safe ? "Ready" : "Adjust colors");
	r.text(fonts_.small, contrast, x + U(26), y + U(458), safe ? p.base_content : rgb(0xFF8A8A));
	if (theme_picker_open_) {
		ui::hints(r, fonts_.small,
				{ { "D-pad", "Saturation / brightness" }, { "L2/R2", "Hue" }, { "L1/R1", "Hue +/-30" },
				  { "\xE2\x96\xA1", "Fine / coarse" }, { "\xC3\x97", "Confirm" }, { "\xE2\x97\x8B", "Cancel" } },
				mx + U(32), my + modal_h - U(24));
	} else {
		ui::hints(r, fonts_.small,
				{ { "D-pad", "Select / preset" }, { "\xC3\x97", "Edit color" }, { "\xE2\x96\xA1", "Advanced" },
				  { "\xE2\x96\xB3", "Reset" }, { "R2", "Apply" }, { "\xE2\x97\x8B", "Cancel" } },
				mx + U(32), my + modal_h - U(24));
	}
}

void SettingsScreen::draw_text_wheel_modal(Renderer &r) {
	const float W = 1920.0f, H = 1080.0f;
	r.rect(0, 0, W, H, rgb(0x000000, 0.80f));

	const float modal_w = S(1160), modal_h = S(710);
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.95f, theme::PRIMARY);

	ui::badge(r, fonts_.small, "GLOBAL APP TEXT COLOR WHEEL", mx + S(32), my + S(24), theme::PRIMARY, theme::PRIMARY_CONTENT);
	r.text(fonts_.card_title, "Customize Global App Text Color", mx + S(32), my + S(78), theme::BASE_CONTENT);
	const std::string preset_tag = std::string("Active Preset: ") + theme::text_color_name(theme::text_color_index());
	const float ptw = ui::badge_width(fonts_.small, preset_tag);
	ui::badge(r, fonts_.small, preset_tag, mx + modal_w - S(32) - ptw, my + S(24), theme::BASE_300, theme::ACCENT);

	const float body_y = my + S(104);
	const float body_h = modal_h - S(164);

	// Left column: 360° Chromatic Color Wheel + HSV Sliders + 24 Quick Swatches
	const float left_x = mx + S(32), left_w = S(640);
	ui::glass_panel(r, left_x, body_y, left_w, body_h, theme::RADIUS_FIELD, theme::BASE_100, 0.92f, theme::BASE_300);
	r.text(fonts_.body, "360\xC2\xB0 Chromatic Text Color Wheel", left_x + S(24), body_y + S(36), theme::BASE_CONTENT);

	const float wheel_cx = left_x + S(132), wheel_cy = body_y + S(156), wheel_r = S(88);
	r.rounded_rect(wheel_cx - wheel_r - S(8), wheel_cy - wheel_r - S(8), (wheel_r + S(8)) * 2, (wheel_r + S(8)) * 2, wheel_r + S(8), theme::BASE_200);

	const int ring_s[4] = { 28, 52, 76, 100 };
	const float ring_rad[4] = { wheel_r * 0.24f, wheel_r * 0.48f, wheel_r * 0.73f, wheel_r * 0.96f };
	const float dot_sz[4] = { S(12), S(14), S(16), S(18) };
	const int disp_v = std::max(35, studio_v_);
	for (int ring = 0; ring < 4; ring++) {
		const int segs = (ring == 0) ? 12 : (ring == 1 ? 18 : 36);
		for (int a = 0; a < segs; a++) {
			const int deg = (a * 360) / segs;
			const float rad = deg * 3.14159265f / 180.0f;
			const float px = wheel_cx + std::cos(rad) * ring_rad[ring];
			const float py = wheel_cy + std::sin(rad) * ring_rad[ring];
			const float ds = dot_sz[ring];
			r.rounded_rect(px - ds / 2, py - ds / 2, ds, ds, ds / 2, rgb(theme::hsv_to_rgb_hex(deg, ring_s[ring], disp_v)));
		}
	}
	r.rounded_rect(wheel_cx - S(10), wheel_cy - S(10), S(20), S(20), S(10), rgb(theme::hsv_to_rgb_hex(0, 0, disp_v)));

	const float sel_rad = studio_h_ * 3.14159265f / 180.0f;
	const float sel_dist = (studio_s_ / 100.0f) * (wheel_r * 0.96f);
	const float ret_x = wheel_cx + std::cos(sel_rad) * sel_dist;
	const float ret_y = wheel_cy + std::sin(sel_rad) * sel_dist;
	const uint32_t active_hex = theme::hsv_to_rgb_hex(studio_h_, studio_s_, studio_v_);
	r.rounded_rect(ret_x - S(13), ret_y - S(13), S(26), S(26), S(13), rgb(0xFFFFFF));
	r.rounded_rect(ret_x - S(10), ret_y - S(10), S(20), S(20), S(10), rgb(0x000000));
	r.rounded_rect(ret_x - S(7), ret_y - S(7), S(14), S(14), S(7), rgb(active_hex));

	const float cbox_x = left_x + S(262), cbox_y = body_y + S(66);
	const float cbox_w = left_w - S(286), cbox_h = S(176);
	r.rounded_rect(cbox_x - S(2), cbox_y - S(2), cbox_w + S(4), cbox_h + S(4), S(14), rgb(0xFFFFFF, 0.25f));
	r.rounded_rect(cbox_x, cbox_y, cbox_w, cbox_h, S(12), rgb(active_hex));
	char hex_title[32];
	snprintf(hex_title, sizeof(hex_title), "#%06X", active_hex & 0xFFFFFFu);
	ui::badge(r, fonts_.body, hex_title, cbox_x + S(16), cbox_y + cbox_h - S(46), rgb(0x000000, 0.72f), rgb(0xFFFFFF));
	r.text(fonts_.small, "Universal Typography Hue", cbox_x + S(16), cbox_y + S(32), contrast_fg(rgb(active_hex)));

	const struct { const char *label; int val; int max_val; const char *unit; } sliders[3] = {
		{ "Hue (Wheel Angle)", studio_h_, 360, "\xC2\xB0" },
		{ "Saturation (Richness)", studio_s_, 100, "%" },
		{ "Brightness (Luminance)", studio_v_, 100, "%" },
	};
	const float sl_top = body_y + S(260), sl_h = S(54), sl_gap = S(8);
	for (int c = 0; c < 3; c++) {
		const float sy = sl_top + c * (sl_h + sl_gap);
		const bool focused = (studio_control_ == c);
		r.rounded_rect(left_x + S(20), sy, left_w - S(40), sl_h, S(10), focused ? theme::PRIMARY : theme::BASE_200);
		const Color lfg = focused ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT;
		r.text(fonts_.small, sliders[c].label, left_x + S(34), sy + S(22), lfg);
		char vbuf[32];
		snprintf(vbuf, sizeof(vbuf), "%d%s", sliders[c].val, sliders[c].unit);
		r.text(fonts_.body, vbuf, left_x + left_w - S(34) - fonts_.body.measure(vbuf), sy + S(24), lfg);

		const float bar_x = left_x + S(34), bar_y = sy + S(34), bar_w = left_w - S(68), bar_h = S(10);
		const float prog = std::clamp((float)sliders[c].val / (float)sliders[c].max_val, 0.0f, 1.0f);
		r.rounded_rect(bar_x, bar_y, bar_w, bar_h, bar_h / 2, rgb(0x000000, 0.45f));
		r.rounded_rect(bar_x, bar_y, std::max(bar_h, bar_w * prog), bar_h, bar_h / 2, focused ? theme::ACCENT : rgb(active_hex));
	}

	const float sw_top = sl_top + 3 * (sl_h + sl_gap) + S(8);
	const bool sw_focused = (studio_control_ == 3);
	r.rounded_rect(left_x + S(20), sw_top, left_w - S(40), S(96), S(10), sw_focused ? theme::PRIMARY.with_alpha(0.35f) : theme::BASE_200);
	r.text(fonts_.small, "24 Quick Chromatic Swatches (\xE2\x97\x80 \xE2\x96\xB6 to pick):", left_x + S(34), sw_top + S(22),
			sw_focused ? theme::ACCENT : theme::BASE_CONTENT_MUTED);
	const float cell_s = S(26), cell_gap = S(18);
	for (int k = 0; k < 24; k++) {
		const int col = k % 12, row = k / 12;
		const float cx = left_x + S(34) + col * (cell_s + cell_gap);
		const float cy = sw_top + S(32) + row * (cell_s + S(6));
		if (sw_focused && k == studio_swatch_) {
			r.rounded_rect(cx - S(3), cy - S(3), cell_s + S(6), cell_s + S(6), S(7), rgb(0xFFFFFF));
		}
		r.rounded_rect(cx, cy, cell_s, cell_s, S(5), rgb(STUDIO_QUICK_SWATCHES[k]));
	}

	// Right column: Live Text Contrast Preview on Active Theme
	const float right_x = left_x + left_w + S(24);
	const float right_w = modal_w - (right_x - mx) - S(32);
	const theme::SchemePreview p = theme::palette_preview(theme::color_scheme_index(), theme::active_palette());
	const Color live_text = rgb(active_hex);

	r.rounded_rect(right_x, body_y, right_w, body_h, theme::RADIUS_FIELD, p.base_100);
	r.vertical_fade(right_x, body_y, right_w, S(130), mix(p.primary, p.accent, 0.35f), 0.16f, 0.0f);
	ui::badge(r, fonts_.small, "LIVE TEXT CONTRAST PREVIEW", right_x + S(20), body_y + S(18), p.accent, contrast_fg(p.accent));
	r.text(fonts_.card_title, p.name, right_x + S(20), body_y + S(70), live_text);

	const float pc_x = right_x + S(20), pc_y = body_y + S(92);
	const float pc_w = right_w - S(40), pc_h = S(186);
	r.rounded_rect(pc_x - S(4), pc_y - S(4), pc_w + S(8), pc_h + S(8), S(14), p.primary);
	ui::glass_panel(r, pc_x, pc_y, pc_w, pc_h, S(11), p.base_200, 0.90f, p.base_300);
	r.rounded_rect(pc_x + S(12), pc_y + S(12), pc_w - S(24), S(104), S(8), p.base_300);
	ui::badge(r, fonts_.small, "4K HDR", pc_x + S(22), pc_y + S(22), p.accent, contrast_fg(p.accent));
	r.text(fonts_.card_title, "Sample Cinema Title", pc_x + S(14), pc_y + S(146), live_text);
	r.text(fonts_.small, "Menus & metadata preview", pc_x + S(14), pc_y + S(170), live_text.with_alpha(0.72f));

	const float b1_y = pc_y + pc_h + S(20);
	const float half_bw = (pc_w - S(12)) * 0.5f;
	r.rounded_rect(pc_x, b1_y, half_bw, S(44), S(22), p.primary);
	r.text(fonts_.body, "\xE2\x96\xB6 Watch", pc_x + S(22), b1_y + S(28), contrast_fg(p.primary));
	r.rounded_rect(pc_x + half_bw + S(12), b1_y, half_bw, S(44), S(22), p.secondary);
	r.text(fonts_.body, "+ Library", pc_x + half_bw + S(32), b1_y + S(28), contrast_fg(p.secondary));

	r.text(fonts_.body, "Universal Typography Preview", pc_x, b1_y + S(82), live_text);
	r.text(fonts_.small, "Applies across Home, Discover, Details, Settings & Search.", pc_x, b1_y + S(110), live_text.with_alpha(0.72f));

	const float dock_y = body_y + body_h - S(72);
	ui::glass_panel(r, pc_x, dock_y, pc_w, S(50), S(25), p.base_200, 0.90f, p.base_300);
	r.rounded_rect(pc_x + S(8), dock_y + S(8), S(96), S(34), S(17), p.primary);
	r.text(fonts_.small, "Home", pc_x + S(30), dock_y + S(31), contrast_fg(p.primary));
	r.text(fonts_.small, "Discover    Library    Settings", pc_x + S(122), dock_y + S(31), live_text.with_alpha(0.78f));

	ui::hints(r, fonts_.small,
			{ { "\xE2\x96\xB2 \xE2\x96\xBC", "H / S / V / Swatch" },
			  { "\xE2\x97\x80 \xE2\x96\xB6", "Adjust" },
			  { "\xC3\x97", "Apply Color" },
			  { "\xE2\x96\xB3", "Reset to Theme Default" },
			  { "\xE2\x97\x8B", "Close" } },
			mx + S(32), my + modal_h - S(22));
}

void SettingsScreen::draw_update_modal(Renderer &r) {
	const float W = 1920.0f, H = 1080.0f;
	r.rect(0, 0, W, H, rgb(0x000000, 0.80f));

	const float modal_w = S(980), modal_h = S(640);
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	const float R = theme::RADIUS_BOX;

	const updater::Status st = updater::status();
	const Color rim_col = (st.state == updater::State::AVAILABLE || st.state == updater::State::READY_TO_INSTALL)
			? theme::ACCENT
			: (st.state == updater::State::ERROR ? theme::ERROR : theme::PRIMARY);
	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.96f, rim_col);

	ui::badge(r, fonts_.small, "GITHUB RELEASES AUTO-UPDATER", mx + S(36), my + S(26), theme::PRIMARY, theme::PRIMARY_CONTENT);
	r.text(fonts_.card_title, "Stremio PS4 Software Update", mx + S(36), my + S(80), theme::BASE_CONTENT);
	const std::string repo_lbl = "Repo: " + (st.repo_slug.empty() ? "Not set" : st.repo_slug);
	r.text(fonts_.small, fonts_.small.ellipsize(repo_lbl, S(420)),
			mx + modal_w - S(36) - fonts_.small.measure(fonts_.small.ellipsize(repo_lbl, S(420))),
			my + S(78), theme::BASE_CONTENT_MUTED);

	// Top version comparison cards
	const float card_y = my + S(106), card_h = S(108);
	const float card_w = (modal_w - S(92)) * 0.5f;
	ui::glass_panel(r, mx + S(36), card_y, card_w, card_h, theme::RADIUS_FIELD, theme::BASE_100, 0.90f, theme::BASE_300);
	r.text(fonts_.small, "INSTALLED VERSION", mx + S(56), card_y + S(34), theme::BASE_CONTENT_MUTED);
	r.text(fonts_.section, "v" + st.current_version, mx + S(56), card_y + S(78), theme::BASE_CONTENT);

	const float rcard_x = mx + S(56) + card_w;
	ui::glass_panel(r, rcard_x, card_y, card_w, card_h, theme::RADIUS_FIELD, theme::BASE_100, 0.90f, rim_col);
	r.text(fonts_.small, "LATEST GITHUB RELEASE", rcard_x + S(20), card_y + S(34), theme::BASE_CONTENT_MUTED);
	std::string latest_lbl = "Idle";
	Color latest_col = theme::BASE_CONTENT;
	if (st.state == updater::State::CHECKING) {
		latest_lbl = "Checking GitHub...";
		latest_col = theme::ACCENT;
	} else if (st.state == updater::State::UP_TO_DATE) {
		latest_lbl = "v" + st.latest_version + " (Up to Date)";
		latest_col = theme::ACCENT;
	} else if (st.state == updater::State::AVAILABLE) {
		latest_lbl = "v" + st.latest_version + " Available";
		latest_col = theme::ACCENT;
	} else if (st.state == updater::State::DOWNLOADING) {
		latest_lbl = "Downloading v" + st.latest_version;
		latest_col = theme::PRIMARY;
	} else if (st.state == updater::State::READY_TO_INSTALL) {
		latest_lbl = "v" + st.latest_version + " PKG Ready";
		latest_col = theme::ACCENT;
	} else if (st.state == updater::State::NOT_CONFIGURED) {
		latest_lbl = "Set GitHub repo slug";
		latest_col = theme::WARNING;
	} else if (st.state == updater::State::ERROR) {
		latest_lbl = "Check / Download Error";
		latest_col = theme::ERROR;
	}
	r.text(fonts_.card_title, fonts_.card_title.ellipsize(latest_lbl, card_w - S(40)), rcard_x + S(20), card_y + S(76), latest_col);

	// Middle panel: Release notes or configuration instructions
	const float notes_y = card_y + card_h + S(18), notes_h = S(210);
	const float full_w = modal_w - S(72);
	ui::glass_panel(r, mx + S(36), notes_y, full_w, notes_h, theme::RADIUS_FIELD, theme::BASE_100, 0.90f, theme::BASE_300);

	if (st.state == updater::State::NOT_CONFIGURED) {
		r.text(fonts_.card_title, "Configure Your GitHub Repository", mx + S(56), notes_y + S(42), theme::WARNING);
		r.text(fonts_.body, "Add your GitHub owner/repo slug to /data/stremio_ps4/ui_scale.cfg:", mx + S(56), notes_y + S(84), theme::BASE_CONTENT);
		r.text(fonts_.card_title, "update_repo=rieuxmin/Stremio-PS4", mx + S(56), notes_y + S(124), theme::ACCENT);
		r.text(fonts_.small, "Then publish GitHub Releases with your compiled .pkg file attached.", mx + S(56), notes_y + S(166), theme::BASE_CONTENT_MUTED);
	} else if (st.state == updater::State::ERROR && !st.error.empty()) {
		r.text(fonts_.card_title, "Update Status", mx + S(56), notes_y + S(42), theme::ERROR);
		r.text(fonts_.body, fonts_.body.ellipsize(st.error, full_w - S(40)), mx + S(56), notes_y + S(86), theme::BASE_CONTENT);
		r.text(fonts_.small, "Press \xE2\x96\xB3 to retry checking GitHub Releases.", mx + S(56), notes_y + S(128), theme::BASE_CONTENT_MUTED);
	} else {
		const std::string title = st.release_title.empty() ? "Release Notes" : st.release_title;
		r.text(fonts_.card_title, fonts_.card_title.ellipsize(title, full_w - S(40)), mx + S(56), notes_y + S(40), theme::BASE_CONTENT);
		std::string notes = st.release_notes;
		if (notes.empty()) {
			notes = (st.state == updater::State::UP_TO_DATE)
					? "You are running the latest published release."
					: "Publish a GitHub Release with a .pkg asset attached to push automatic updates.";
		}
		// Render up to 4 wrapped lines cleanly inside notes panel
		const float max_nw = full_w - S(48);
		float ly = notes_y + S(78);
		size_t pos = 0;
		for (int line = 0; line < 4 && pos < notes.size(); line++) {
			size_t nl = notes.find('\n', pos);
			if (nl == std::string::npos) nl = notes.size();
			std::string chunk = notes.substr(pos, nl - pos);
			if (!chunk.empty() && chunk.back() == '\r') chunk.pop_back();
			if (chunk.empty()) {
				pos = nl + 1;
				line--;
				continue;
			}
			// Fit words onto line
			std::string fit = fonts_.small.ellipsize(chunk, max_nw);
			if (fit.size() < chunk.size() && line < 3) {
				size_t cut = chunk.rfind(' ', fit.size() > 3 ? fit.size() - 3 : fit.size());
				if (cut != std::string::npos && cut > 8) {
					fit = chunk.substr(0, cut);
					pos += cut + 1;
				} else {
					pos = nl + 1;
				}
			} else {
				pos = nl + 1;
			}
			r.text(fonts_.small, fit, mx + S(56), ly, theme::BASE_CONTENT_MUTED);
			ly += S(30);
		}
	}

	// Bottom PKG Storage & Download Bar Panel
	const float pkg_y = notes_y + notes_h + S(16), pkg_h = S(112);
	ui::glass_panel(r, mx + S(36), pkg_y, full_w, pkg_h, theme::RADIUS_FIELD, theme::BASE_100, 0.92f,
			st.state == updater::State::READY_TO_INSTALL ? theme::ACCENT : theme::BASE_300);

	if (st.state == updater::State::DOWNLOADING) {
		const float frac = st.total_bytes > 0 ? std::clamp((float)((double)st.downloaded_bytes / (double)st.total_bytes), 0.0f, 1.0f) : 0.0f;
		const int pct = (int)(frac * 100.0f + 0.5f);
		std::string prog_str = "Downloading " + st.pkg_name + "  \xE2\x86\x92  /data/pkg/   (" + format_mb_str(st.downloaded_bytes);
		if (st.total_bytes > 0) prog_str += " / " + format_mb_str(st.total_bytes);
		prog_str += "  \xC2\xB7  " + std::to_string(pct) + "%)";
		r.text(fonts_.body, fonts_.body.ellipsize(prog_str, full_w - S(40)), mx + S(56), pkg_y + S(38), theme::BASE_CONTENT);
		ui::progress(r, mx + S(56), pkg_y + S(58), full_w - S(112), S(14), frac);
		r.text(fonts_.small, "Streaming directly to storage in 64 KB chunks. Press \xC3\x97 to cancel.", mx + S(56), pkg_y + S(94), theme::BASE_CONTENT_MUTED);
	} else if (st.state == updater::State::READY_TO_INSTALL) {
		r.text(fonts_.card_title, "Download Complete! Ready for GoldHEN Package Installer", mx + S(56), pkg_y + S(40), theme::ACCENT);
		r.text(fonts_.body, fonts_.body.ellipsize("Saved to: " + st.saved_path, full_w - S(40)), mx + S(56), pkg_y + S(72), theme::BASE_CONTENT);
		r.text(fonts_.small, "Exit app \xE2\x86\x92 PS4 Home \xE2\x86\x92 GoldHEN \xE2\x86\x92 Package Installer \xE2\x86\x92 Install PKG.", mx + S(56), pkg_y + S(98), theme::BASE_CONTENT_MUTED);
	} else {
		const std::string target_file = st.pkg_name.empty() ? "No .pkg asset in release yet" : (st.pkg_name + "  \xE2\x86\x92  /data/pkg/");
		r.text(fonts_.body, "PS4 PKG Destination:  " + fonts_.body.ellipsize(target_file, full_w - S(260)), mx + S(56), pkg_y + S(44), theme::BASE_CONTENT);
		r.text(fonts_.small,
				st.state == updater::State::AVAILABLE
						? "Press \xC3\x97 to download the new PKG directly to PS4 storage."
						: "PKG downloads save straight to /data/pkg/ for one-click GoldHEN installation.",
				mx + S(56), pkg_y + S(82), st.state == updater::State::AVAILABLE ? theme::ACCENT : theme::BASE_CONTENT_MUTED);
	}

	const char *accept_lbl = "Check Now";
	if (st.state == updater::State::AVAILABLE || (st.state == updater::State::ERROR && !st.pkg_url.empty())) accept_lbl = "Download PKG";
	else if (st.state == updater::State::DOWNLOADING) accept_lbl = "Cancel Download";
	else if (st.state == updater::State::READY_TO_INSTALL) accept_lbl = "Done";

	if (st.state == updater::State::AVAILABLE) {
		ui::hints(r, fonts_.small,
				{ { "\xC3\x97", accept_lbl }, { "\xE2\x96\xB3", "Re-Check" }, { "\xE2\x96\xA1", "Skip Version" }, { "\xE2\x97\x8B", "Close" } },
				mx + S(36), my + modal_h - S(22));
	} else {
		ui::hints(r, fonts_.small,
				{ { "\xC3\x97", accept_lbl }, { "\xE2\x96\xB3", "Re-Check" }, { "\xE2\x97\x8B", "Close" } },
				mx + S(36), my + modal_h - S(22));
	}
}
