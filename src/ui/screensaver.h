// Low-brightness online-wallpaper screensaver.
// Triggered either after the 1-minute "Are You Still Watching?" timeout (after N
// consecutive TV episodes) or when any screen in the app is left untouched for
// longer than the configured idle sleep timer (default 5 minutes).
// Wakes immediately on any controller input.
#pragma once

#include "../render/renderer.h"
#include "screen.h"

#include <cstdint>
#include <string>
#include <vector>

namespace screensaver {

struct WallpaperCredit {
	uint64_t page_id;
	std::string category;
	std::string title;
	std::string author;
	std::string license;
	std::string license_url;
	std::string source_url;
	bool excluded;
};

// Immediately activates the low-brightness wallpaper screensaver.
void trigger();

// Activates the preview and allows an immediate retry after an earlier failure.
void preview();

// Immediately retries missing or failed reviewed images without discarding the saved gallery.
void refresh_gallery();

// Short status for Settings; detailed failures are written to the app log.
std::string status_text();

// Credits stay available in Settings; they are not drawn over the wallpaper.
std::vector<WallpaperCredit> wallpaper_credits();
bool category_enabled(int category);
bool toggle_category(int category);
bool toggle_excluded(uint64_t page_id);

// Dismisses the screensaver and resets the idle timer.
void dismiss();

// Returns true if the screensaver is currently active.
bool is_active();

// Updates the global idle timer and background wallpaper refresh.
// Returns true if the screensaver is active (or just woke up this frame and
// consumed the controller button press so the underlying screen isn't clicked).
bool update(double dt, uint32_t held, uint32_t pressed, bool playback_prevents_idle);

// Draws the wallpaper, fading clock, or black-background clock fallback.
void draw(Renderer &r, Fonts &fonts);

// Cached wallpaper for screens that use the screensaver gallery as a backdrop.
Texture cached_background();

} // namespace screensaver
