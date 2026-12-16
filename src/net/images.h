// Remote artwork: downloaded and decoded (stb_image) on HTTP worker threads,
// uploaded as textures on the main thread, kept in an LRU cache.
#pragma once

#include "../render/renderer.h"
#include "image_download_state.h"

#include <string>
#include <vector>
#include <functional>

namespace images {

using State = DownloadState;

// Returns the texture for `url` if it's ready; otherwise starts loading it
// (once) and returns an invalid texture. Call every frame for visible items.
// Pass `blurred = true` to get the anti-spoiler blurred texture variant.
// Returned by value (16 bytes) so map rehashing or VRAM eviction never dangles references.
Texture get(const std::string &url, State *state = nullptr, bool blurred = false);

// Full-HD screensaver images use their own persistent file and are decoded on
// an HTTP worker; the texture is uploaded on the main thread like normal art.
Texture get_full_resolution(const std::string &key, const std::string &path, State *state = nullptr,
		const std::string &expected_sha1 = {}, bool fit = false);
void download_full_resolution(const std::string &key, const std::string &url, const std::string &path,
		std::function<void(bool, const std::string &)> on_done, const std::string &expected_sha1 = {});
void release_full_resolution(const std::string &key);

// First ready texture among `urls` (artwork fallbacks, best first); keeps
// loading the next candidate while earlier ones fail.
Texture first(const std::vector<std::string> &urls, bool blurred = false);

// Uploads decoded images (a few per frame) and evicts old ones. Main thread.
void update();

// Frees cached GPU textures down to at most `max_keep` entries so full-screen
// 1080p video playback always has plenty of Piglet VRAM available.
void trim_vram(size_t max_keep = 24);

// Persistent disk image cache statistics & management (main thread).
uint64_t disk_cache_bytes();
size_t disk_cache_count();
float disk_cache_usage_ratio();
void prune_disk_cache();
void clear_disk_cache();

// Checks once on startup whether the disk cache is above 90% full (and auto-prunes
// oldest/least-viewed images if nearing full). Returns true if the 10-second
// startup warning popup should be displayed.
bool check_startup_cache_warning(std::string &out_msg, float &out_ratio);

} // namespace images
