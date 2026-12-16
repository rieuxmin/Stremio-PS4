#include "screensaver.h"

#include "../core/commons_wallpapers.h"
#include "../core/curated_wallpapers.h"
#include "../core/json.h"
#include "../core/wallpaper_rotation.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace screensaver {
namespace {

using theme::S;

constexpr int64_t RETRY_SECONDS = 6 * 60 * 60;
constexpr size_t GALLERY_SIZE = wallpapers::CURATED_COUNT;
constexpr int FILTER_VERSION = 4;
constexpr size_t NO_INDEX = (size_t)-1;
const char *METADATA_FILE = "screensaver_wallpaper.json";
const char *PREFERENCES_FILE = "screensaver_preferences.json";
const char *const CATEGORY_NAMES[] = { "Nature", "Space", "Art", "Music", "Cars" };
constexpr int CATEGORY_COUNT = 5;
constexpr int ALL_CATEGORIES = (1 << CATEGORY_COUNT) - 1;

struct CachedWallpaper {
	commons::Wallpaper source;
	std::string key;
	std::string file;
	int64_t downloaded_at = 0;
};

bool g_active = false;
bool g_metadata_loaded = false;
bool g_refreshing = false;
std::string g_status = "Not checked";
double g_idle_sec = 0.0;
double g_total_time = 0.0;
double g_rotation_elapsed = 0.0;
int64_t g_retry_after = 0;
int64_t g_refresh_completed_at = 0;
std::vector<CachedWallpaper> g_gallery;
std::vector<bool> g_failed_gallery;
size_t g_downloaded_count = 0;
std::string g_last_download_error;
size_t g_display_index = NO_INDEX;
size_t g_pending_index = NO_INDEX;
uint64_t g_refresh_generation = 0;
int g_category_mask = ALL_CATEGORIES;
std::unordered_set<uint64_t> g_excluded;

int category_index(const std::string &name) {
	for (int i = 0; i < CATEGORY_COUNT; ++i) if (name == CATEGORY_NAMES[i]) return i;
	return -1;
}

bool enabled(const CachedWallpaper &item) {
	const int category = item.source.categories.empty() ? -1 : category_index(item.source.categories[0]);
	return category >= 0 && (g_category_mask & (1 << category)) &&
			g_excluded.count(item.source.page_id) == 0;
}

bool fits_screen(const CachedWallpaper &item) {
	const wallpapers::CuratedImage *source = wallpapers::curated_image(item.source.page_id);
	return source && source->fit;
}

bool save_preferences() {
	Json prefs = Json::object();
	prefs.set("categories", g_category_mask);
	prefs.set("categories_version", 2);
	Json excluded = Json::array();
	for (uint64_t id : g_excluded) excluded.push(id);
	prefs.set("excluded", excluded);
	if (platform::write_file(platform::data_dir() + PREFERENCES_FILE, prefs.dump())) return true;
	platform::log("screensaver: could not save wallpaper preferences");
	return false;
}

bool valid_cache_file(const std::string &name) {
	if (name.compare(0, 12, "screensaver_") != 0 || name.size() < 17 ||
			name.compare(name.size() - 4, 4, ".img") != 0) return false;
	for (size_t i = 12; i + 4 < name.size(); ++i) {
		if ((name[i] < '0' || name[i] > '9') && name[i] != '_') return false;
	}
	return true;
}

bool read_entry(const Json &record, CachedWallpaper &out) {
	out.file = record["file"].as_string("");
	out.key = record["key"].as_string("");
	const std::string key_suffix = out.key.compare(0, 14, "screensaver://") == 0
			? out.key.substr(14) : std::string();
	if (!valid_cache_file(out.file) || key_suffix.empty() || key_suffix.find_first_not_of(
				"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos) {
		return false;
	}
	out.source.page_id = (uint64_t)record["page_id"].as_int();
	out.source.width = (int)record["width"].as_int();
	out.source.height = (int)record["height"].as_int();
	out.source.title = record["title"].as_string("Wikimedia Commons wallpaper");
	out.source.sha1 = record["sha1"].as_string("");
	out.source.image_description = record["image_description"].as_string("");
	if (record["categories"].is_array()) {
		for (const Json &category : record["categories"].elements()) {
			const std::string name = category.as_string("");
			if (!name.empty()) out.source.categories.push_back(name);
		}
	}
	out.source.page_url = record["page_url"].as_string("");
	out.source.image_url = record["image_url"].as_string("");
	out.source.author = record["author"].as_string("Author not listed");
	out.source.license = record["license"].as_string("");
	out.source.license_url = record["license_url"].as_string("");
	out.downloaded_at = record["downloaded_at"].as_int();
	return true;
}

commons::Wallpaper curated_source(const wallpapers::CuratedImage &image) {
	commons::Wallpaper source;
	source.page_id = image.page_id;
	source.width = image.width;
	source.height = image.height;
	source.title = image.title;
	source.sha1 = image.sha1;
	source.categories.push_back(image.category);
	source.page_url = image.page_url;
	source.image_url = image.image_url;
	source.author = image.author;
	source.license = image.license;
	source.license_url = image.license_url;
	return source;
}

void load_metadata() {
	if (g_metadata_loaded) return;
	g_metadata_loaded = true;
	std::string data;
	if (platform::read_file(platform::data_dir() + PREFERENCES_FILE, data)) {
		std::string error;
		const Json prefs = Json::parse(data, &error);
		if (error.empty() && prefs.is_object()) {
			const int64_t mask = prefs["categories"].as_int(ALL_CATEGORIES);
			if (mask >= 0 && mask <= ALL_CATEGORIES) {
				g_category_mask = (int)mask;
				if (prefs["categories_version"].as_int(1) < 2 && mask > 0) g_category_mask |= 16;
			}
			for (const Json &id : prefs["excluded"].elements()) {
				const uint64_t value = (uint64_t)id.as_int(0);
				if (wallpapers::curated_image(value)) g_excluded.insert(value);
			}
		} else {
			platform::log("screensaver: wallpaper preferences are invalid");
		}
	}
	data.clear();
	if (!platform::read_file(platform::data_dir() + METADATA_FILE, data)) return;
	std::string error;
	const Json metadata = Json::parse(data, &error);
	if (!error.empty() || !metadata.is_object()) {
		g_status = "Cache data invalid";
		platform::log("screensaver: cached wallpaper metadata is invalid");
		return;
	}
	std::unordered_set<std::string> identities;
	std::unordered_set<std::string> keys;
	std::unordered_set<std::string> files;
	if (metadata["wallpapers"].is_array()) {
		for (const Json &record : metadata["wallpapers"].elements()) {
			CachedWallpaper item;
			if (!read_entry(record, item)) continue;
			const wallpapers::CuratedImage *approved = wallpapers::curated_image(item.source.page_id);
			if (approved && !identities.count(std::to_string(approved->page_id)) &&
					!keys.count(item.key) && !files.count(item.file)) {
				identities.insert(std::to_string(approved->page_id));
				keys.insert(item.key);
				files.insert(item.file);
				item.source = curated_source(*approved);
				g_gallery.push_back(std::move(item));
			}
		}
		g_refresh_completed_at = metadata["refresh_completed_at"].as_int();
	}
	g_failed_gallery.assign(g_gallery.size(), false);
	g_status = g_gallery.empty() ? "No saved wallpapers"
			: std::to_string(g_gallery.size()) + " wallpapers saved";
	platform::log("screensaver: loaded %zu cached wallpapers", g_gallery.size());
}

bool cache_is_current(int64_t now) {
	return g_gallery.size() >= GALLERY_SIZE && g_refresh_completed_at > 0 &&
			!wallpapers::refresh_due(now, g_refresh_completed_at,
					theme::wallpaper_refresh_interval_days());
}

Json serialize_wallpaper(const CachedWallpaper &item) {
	Json record = Json::object();
	record.set("key", item.key);
	record.set("file", item.file);
	record.set("page_id", (int64_t)item.source.page_id);
	record.set("width", item.source.width);
	record.set("height", item.source.height);
	record.set("title", item.source.title);
	record.set("sha1", item.source.sha1);
	record.set("image_description", item.source.image_description);
	Json categories = Json::array();
	for (const std::string &category : item.source.categories) categories.push(category);
	record.set("categories", categories);
	record.set("page_url", item.source.page_url);
	record.set("image_url", item.source.image_url);
	record.set("author", item.source.author);
	record.set("license", item.source.license);
	record.set("license_url", item.source.license_url);
	record.set("downloaded_at", item.downloaded_at);
	return record;
}

Json make_gallery_metadata(const std::vector<CachedWallpaper> &gallery, int64_t completed_at) {
	Json metadata = Json::object();
	Json wallpapers = Json::array();
	for (const CachedWallpaper &item : gallery) wallpapers.push(serialize_wallpaper(item));
	metadata.set("wallpapers", wallpapers);
	metadata.set("refresh_completed_at", completed_at);
	metadata.set("filter_version", FILTER_VERSION);
	return metadata;
}

void finish_gallery_refresh(uint64_t generation) {
	if (generation != g_refresh_generation) return;
	g_refreshing = false;
	if (g_downloaded_count == 0 && (!g_last_download_error.empty() || g_gallery.empty())) {
		g_status = g_last_download_error.empty() ? "Download failed" : g_last_download_error;
		g_retry_after = platform::unix_time() + RETRY_SECONDS;
		platform::log("screensaver: no new wallpapers downloaded; keeping the saved gallery");
		return;
	}
	const bool complete = g_gallery.size() == GALLERY_SIZE &&
			std::none_of(g_failed_gallery.begin(), g_failed_gallery.end(), [](bool value) { return value; });
	const int64_t completed_at = platform::unix_time();
	if (!platform::write_file(platform::data_dir() + METADATA_FILE,
				make_gallery_metadata(g_gallery, complete ? completed_at : 0).dump())) {
		g_status = "Cache write failed";
		platform::log("screensaver: could not save wallpaper gallery metadata");
		g_retry_after = completed_at + RETRY_SECONDS;
		return;
	}
	g_refresh_completed_at = complete ? completed_at : 0;
	g_retry_after = complete ? 0 : completed_at + RETRY_SECONDS;
	g_status = complete ? std::to_string(g_gallery.size()) + " wallpapers ready"
			: "Partial gallery; retry later";
	platform::log("screensaver: refreshed wallpaper gallery with %zu Commons images", g_gallery.size());
}

void download_candidate(const std::shared_ptr<std::vector<commons::Wallpaper>> &candidates,
		size_t start, size_t attempt, uint64_t generation) {
	if (!candidates || attempt >= candidates->size()) {
		finish_gallery_refresh(generation);
		return;
	}
	const commons::Wallpaper wallpaper = (*candidates)[(start + attempt) % candidates->size()];
	for (size_t i = 0; i < g_gallery.size(); ++i) {
		if (g_gallery[i].source.page_id == wallpaper.page_id &&
				i < g_failed_gallery.size() && !g_failed_gallery[i]) {
			download_candidate(candidates, start, attempt + 1, generation);
			return;
		}
	}
	const int64_t now = platform::unix_time();
	const std::string suffix = std::to_string(wallpaper.page_id) + "_" +
			std::to_string(now) + "_" + std::to_string(generation) + "_" + std::to_string(attempt);
	const std::string key = "screensaver://commons-" + suffix;
	const std::string file = "screensaver_" + suffix + ".img";
	const std::string path = platform::data_dir() + file;
	platform::log("screensaver: downloading Commons candidate %zu (%llu, %dx%d)",
			g_downloaded_count + 1, (unsigned long long)wallpaper.page_id,
			wallpaper.width, wallpaper.height);
	g_status = "Downloading " + std::to_string(g_downloaded_count + 1) +
			"/" + std::to_string(GALLERY_SIZE);
	images::download_full_resolution(key, wallpaper.image_url, path,
			[candidates, start, attempt, wallpaper, key, file, generation](bool ok, const std::string &error) {
				if (generation != g_refresh_generation) {
					images::release_full_resolution(key);
					platform::remove_file(platform::data_dir() + file);
					return;
				}
				if (!ok) {
					images::release_full_resolution(key);
					if (error.find("reviewed") != std::string::npos) {
						g_last_download_error = "Image changed; review needed";
					} else if (error.find("decode") != std::string::npos || error.find("image") != std::string::npos) {
						g_last_download_error = "Image rejected";
					} else if (error.find("persist") != std::string::npos) {
						g_last_download_error = "Cache write failed";
					} else {
						g_last_download_error = "Download failed";
					}
					g_status = g_last_download_error;
					platform::log("screensaver: Commons image %llu failed: %s",
							(unsigned long long)wallpaper.page_id, error.c_str());
					download_candidate(candidates, start, attempt + 1, generation);
					return;
				}
				CachedWallpaper item;
				item.source = wallpaper;
				item.key = key;
				item.file = file;
				item.downloaded_at = platform::unix_time();
				std::vector<CachedWallpaper> merged = g_gallery;
				std::vector<bool> failed = g_failed_gallery;
				auto old = std::find_if(merged.begin(), merged.end(), [&](const CachedWallpaper &entry) {
					return entry.source.page_id == item.source.page_id;
				});
				const size_t index = (size_t)(old - merged.begin());
				if (old == merged.end()) {
					merged.push_back(item);
					failed.push_back(false);
				} else {
					*old = item;
					failed[index] = false;
				}
				if (!platform::write_file(platform::data_dir() + METADATA_FILE,
							make_gallery_metadata(merged, 0).dump())) {
					images::release_full_resolution(key);
					platform::remove_file(platform::data_dir() + file);
					g_last_download_error = "Cache write failed";
					platform::log("screensaver: could not save partial wallpaper gallery");
					g_status = g_last_download_error;
					g_refreshing = false;
					g_retry_after = platform::unix_time() + RETRY_SECONDS;
					return;
				}
				if (index < g_gallery.size()) {
					images::release_full_resolution(g_gallery[index].key);
					if (g_display_index == index) g_display_index = NO_INDEX;
					if (g_pending_index == index) g_pending_index = NO_INDEX;
				}
				g_gallery.swap(merged);
				g_failed_gallery.swap(failed);
				++g_downloaded_count;
				download_candidate(candidates, start, attempt + 1, generation);
			}, wallpaper.sha1);
}

void refresh_wallpaper() {
	if (g_refreshing) return;
	const int64_t now = platform::unix_time();
	if (now < g_retry_after || cache_is_current(now)) return;
	g_refreshing = true;
	g_downloaded_count = 0;
	g_last_download_error.clear();
	g_status = "Checking reviewed wallpapers";
	platform::log("screensaver: starting reviewed gallery refresh");
	auto candidates = std::make_shared<std::vector<commons::Wallpaper>>();
	for (const wallpapers::CuratedImage &image : wallpapers::CURATED) {
		candidates->push_back(curated_source(image));
	}
	download_candidate(candidates, 0, 0, ++g_refresh_generation);
}

float bounce(double time, float low, float high, float pixels_per_second) {
	if (high <= low) return low;
	const double span = (double)(high - low);
	double phase = std::fmod(time * pixels_per_second, span * 2.0);
	if (phase < 0.0) phase += span * 2.0;
	if (phase > span) phase = span * 2.0 - phase;
	return low + (float)phase;
}

size_t next_gallery_index(size_t from) {
	if (g_gallery.empty()) return NO_INDEX;
	for (size_t offset = 1; offset <= g_gallery.size(); ++offset) {
		const size_t index = (from + offset) % g_gallery.size();
		if (enabled(g_gallery[index]) && index < g_failed_gallery.size() && !g_failed_gallery[index]) return index;
	}
	return NO_INDEX;
}

size_t manual_gallery_index(size_t from, int direction) {
	if (g_gallery.empty()) return NO_INDEX;
	size_t index = from;
	for (size_t offset = 0; offset < g_gallery.size(); ++offset) {
		index = wallpapers::cycle_index(index, direction, g_gallery.size());
		if (enabled(g_gallery[index]) && (index >= g_failed_gallery.size() || !g_failed_gallery[index])) return index;
	}
	return NO_INDEX;
}

void release_gallery_textures() {
	for (const CachedWallpaper &item : g_gallery) images::release_full_resolution(item.key);
}

} // namespace

void trigger() {
	if (!g_active) {
		g_active = true;
		g_total_time = 0.0;
		g_rotation_elapsed = 0.0;
	}
}

void preview() {
	g_retry_after = 0;
	if (!cache_is_current(platform::unix_time())) g_status = "Checking reviewed wallpapers";
	trigger();
}

void refresh_gallery() {
	load_metadata();
	++g_refresh_generation;
	g_refreshing = false;
	g_pending_index = NO_INDEX;
	g_refresh_completed_at = 0;
	g_retry_after = 0;
	g_metadata_loaded = true;
	g_status = "Checking reviewed wallpapers";
	refresh_wallpaper();
	platform::log("screensaver: user requested a clean wallpaper refresh");
}

std::string status_text() {
	return g_status;
}

std::vector<WallpaperCredit> wallpaper_credits() {
	load_metadata();
	std::vector<WallpaperCredit> credits;
	credits.reserve(wallpapers::CURATED_COUNT);
	for (const wallpapers::CuratedImage &image : wallpapers::CURATED) {
		credits.push_back({ image.page_id, image.category, image.title, image.author, image.license,
				image.license_url, image.page_url, g_excluded.count(image.page_id) != 0 });
	}
	return credits;
}

bool category_enabled(int category) {
	load_metadata();
	return category >= 0 && category < CATEGORY_COUNT && (g_category_mask & (1 << category));
}

bool toggle_category(int category) {
	load_metadata();
	if (category < 0 || category >= CATEGORY_COUNT) return false;
	g_category_mask ^= 1 << category;
	if (!save_preferences()) {
		g_category_mask ^= 1 << category;
		return false;
	}
	release_gallery_textures();
	g_display_index = g_pending_index = NO_INDEX;
	return true;
}

bool toggle_excluded(uint64_t page_id) {
	load_metadata();
	if (!wallpapers::curated_image(page_id)) return false;
	const bool was_excluded = g_excluded.erase(page_id) != 0;
	if (!was_excluded) g_excluded.insert(page_id);
	if (!save_preferences()) {
		if (was_excluded) g_excluded.insert(page_id);
		else g_excluded.erase(page_id);
		return false;
	}
	release_gallery_textures();
	g_display_index = g_pending_index = NO_INDEX;
	return true;
}

void dismiss() {
	g_active = false;
	g_idle_sec = 0.0;
	release_gallery_textures();
	g_display_index = NO_INDEX;
	g_pending_index = NO_INDEX;
}

bool is_active() {
	return g_active;
}

bool update(double dt, uint32_t held, uint32_t pressed, bool playback_prevents_idle) {
	static double boot_uptime = 0.0;
	boot_uptime += dt;
	if (g_active || theme::screensaver_enabled()) {
		load_metadata();
		if (g_active || boot_uptime >= 15.0) {
			refresh_wallpaper();
		}
	}
	if (g_active && !g_gallery.empty()) {
		if (g_display_index == NO_INDEX && g_pending_index == NO_INDEX) {
			g_pending_index = next_gallery_index(g_gallery.size() - 1);
		}
		if (g_display_index != NO_INDEX && g_pending_index == NO_INDEX) {
			g_rotation_elapsed += dt;
			if (g_gallery.size() > 1 && g_rotation_elapsed >= wallpapers::ROTATION_SECONDS) {
				const size_t step = wallpapers::rotation_index(g_rotation_elapsed, g_gallery.size());
				g_pending_index = (g_display_index + step) % g_gallery.size();
				if (g_failed_gallery[g_pending_index] || !enabled(g_gallery[g_pending_index]))
					g_pending_index = next_gallery_index(g_display_index);
			}
		}
		for (size_t attempts = 0; g_pending_index != NO_INDEX && attempts < g_gallery.size(); ++attempts) {
			const size_t target = g_pending_index;
			images::State state = images::State::FAILED;
			images::get_full_resolution(g_gallery[target].key,
					platform::data_dir() + g_gallery[target].file, &state,
					g_gallery[target].source.sha1, fits_screen(g_gallery[target]));
			if (state == images::State::READY) {
				if (g_display_index != NO_INDEX && g_display_index != target) {
					images::release_full_resolution(g_gallery[g_display_index].key);
				}
				g_display_index = target;
				g_pending_index = NO_INDEX;
				g_rotation_elapsed = 0.0;
				if (!g_refreshing && platform::unix_time() >= g_retry_after) {
					g_status = "Ready \xC2\xB7 " + std::to_string(g_gallery.size());
				}
				break;
			}
			if (state == images::State::FAILED) {
				g_failed_gallery[target] = true;
				g_refresh_completed_at = 0;
				platform::log("screensaver: cached wallpaper %llu failed to load",
						(unsigned long long)g_gallery[target].source.page_id);
				g_pending_index = next_gallery_index(target);
				if (g_pending_index == NO_INDEX) g_status = "Cached images failed";
			} else {
				break;
			}
		}
	}

	const bool any_input = (held != 0) || (pressed != 0);
	if (g_active) {
		if (wallpapers::is_wake_input(pressed, platform::DIRECTIONS)) {
			dismiss();
			return true;
		}
		const uint32_t directions = pressed & platform::DIRECTIONS;
		if (directions != 0 && !g_gallery.empty()) {
			const int direction = wallpapers::direction_step(directions,
					platform::BUTTON_RIGHT | platform::BUTTON_DOWN,
					platform::BUTTON_LEFT | platform::BUTTON_UP);
			size_t from = g_pending_index != NO_INDEX ? g_pending_index : g_display_index;
			if (from == NO_INDEX) from = direction > 0 ? g_gallery.size() - 1 : 0;
			g_pending_index = manual_gallery_index(from, direction);
			g_rotation_elapsed = 0.0;
		}
		g_total_time += dt;
		return true;
	}
	if (any_input || playback_prevents_idle || !theme::screensaver_enabled()) {
		g_idle_sec = 0.0;
		return false;
	}
	g_idle_sec += dt;
	const double timeout_sec = (double)std::max(1, theme::idle_screensaver_minutes()) * 60.0;
	if (g_idle_sec >= timeout_sec) {
		trigger();
		return true;
	}
	return false;
}

void draw(Renderer &r, Fonts &fonts) {
	if (!g_active) return;
	const float W = 1920.0f, H = 1080.0f;
	images::State state = images::State::FAILED;
	Texture wallpaper;
	if (g_display_index < g_gallery.size()) {
		const CachedWallpaper &current = g_gallery[g_display_index];
		wallpaper = images::get_full_resolution(current.key,
				platform::data_dir() + current.file, &state, current.source.sha1, fits_screen(current));
	}
	const bool has_wallpaper = state == images::State::READY && wallpaper.valid();
	r.rect(0, 0, W, H, rgb(0x000000, 1.0f));
	if (has_wallpaper) {
		if (fits_screen(g_gallery[g_display_index])) {
			const wallpapers::FitRect fit = wallpapers::fit_rect((float)wallpaper.picture_width(),
					(float)wallpaper.height, W, H);
			r.image(wallpaper, fit.x, fit.y, fit.width, fit.height);
		} else {
			r.image_cover(wallpaper, 0, 0, W, H);
		}
	}

	const float brightness = std::clamp(theme::screensaver_brightness_pct() / 100.0f, 0.15f, 1.0f);
	if (brightness < 0.99f) r.rect(0, 0, W, H, rgb(0x000000, 1.0f - brightness));
	if (!has_wallpaper) {
		const std::string clock = theme::format_clock_time();
		const float width = fonts.page_header.measure(clock);
		const float x = bounce(g_total_time, S(64), W - S(64) - width, 310.0f);
		const float y = bounce(g_total_time, S(100), H - S(112), 190.0f);
		r.text(fonts.page_header, clock, x, y, rgb(0xF8FAFC, 0.9f));
		const std::string hint = "Press any button to wake";
		const float hint_width = fonts.small.measure(hint);
		r.text(fonts.small, hint, (W - hint_width) / 2.0f, H - S(36), rgb(0xCBD5E1, 0.75f));
		return;
	}
	if (theme::clock_enabled()) {
		const float alpha = (float)wallpapers::clock_opacity(g_total_time);
		const std::string clock = theme::format_clock_time();
		const float width = fonts.page_header.measure(clock);
		const float x = W - S(54) - width;
		const float y = H - S(42);
		r.text(fonts.page_header, clock, x + S(2), y + S(2), rgb(0x000000, alpha * 0.7f));
		r.text(fonts.page_header, clock, x, y, rgb(0xF8FAFC, alpha));
	}
}

Texture cached_background() {
	load_metadata();
	if (g_gallery.empty()) return Texture{};
	const size_t selected = next_gallery_index(g_gallery.size() - 1);
	if (selected == NO_INDEX) return Texture{};
	images::State state = images::State::FAILED;
	Texture tex = images::get_full_resolution(g_gallery[selected].key,
			platform::data_dir() + g_gallery[selected].file, &state,
			g_gallery[selected].source.sha1, fits_screen(g_gallery[selected]));
	if (state == images::State::FAILED && selected < g_failed_gallery.size()) {
		g_failed_gallery[selected] = true;
		g_refresh_completed_at = 0;
	}
	return tex;
}

} // namespace screensaver
