#include "images.h"
#include "../core/curated_wallpapers.h"

#include "../platform/platform.h"
#include "../platform/scope_exit.h"
#include "../platform/threads.h"
#include "../ui/theme.h"
#include "http.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <new>
#include <unordered_map>

namespace images {
namespace {

const int MAX_WIDTH = 640;          // keep all artwork <= 640px wide (~0.5-0.9 MB VRAM) so Piglet never runs out of memory
const size_t MAX_TEXTURES = 96;     // bounded VRAM use; leave room for 1080p video playback
const int UPLOADS_PER_FRAME = 4;    // fast texture uploads without frame hitches
const int MAX_IN_FLIGHT = 4;        // keep two of six HTTP workers available for API and stream requests
// Limits checked before decoding: a small file can claim a huge picture.
const size_t MAX_FILE = 16 * 1024 * 1024;
const size_t MAX_DISK_ITEM_BYTES = 2 * 1024 * 1024; // cache larger source artwork within the configured disk cap
const size_t MAX_DISK_ITEMS = 8500;            // hard cap on number of cached files for 500 MB
const int MAX_SIDE = 8192;
const int64_t MAX_PIXELS = 4096LL * 4096; // 64 MB as RGBA

bool size_ok(int w, int h) {
	return w > 0 && h > 0 && w <= MAX_SIDE && h <= MAX_SIDE && (int64_t)w * h <= MAX_PIXELS;
}

struct Decoded {
	int width = 0, height = 0;
	std::vector<uint8_t> rgba;
	int blur_width = 0, blur_height = 0;
	std::vector<uint8_t> blur_rgba;
	uint32_t saved_disk_bytes = 0;
};

struct Entry {
	State state = State::LOADING;
	bool in_flight = false;
	Texture texture;
	Texture blurred_texture;
	int blur_width = 0, blur_height = 0;
	std::vector<uint8_t> blur_rgba;
	uint64_t last_used = 0;
	std::string disk_hash;
};

struct DiskRecord {
	std::string hash;
	uint32_t bytes = 0;
};

std::unordered_map<std::string, Entry> g_entries;
std::deque<std::pair<std::string, std::shared_ptr<Decoded>>> g_pending;
std::vector<std::string> g_queued_urls;
int g_in_flight = 0;
uint64_t g_frame = 0;
const Texture INVALID;
threads::Mutex g_io_decode_mutex;
threads::Mutex g_index_file_mutex;

bool g_disk_loaded = false;
bool g_startup_checked = false;
std::deque<DiskRecord> g_disk_lru; // front = oldest / least recently viewed, back = newest / most recently viewed
std::unordered_map<std::string, uint32_t> g_disk_map;
uint64_t g_disk_bytes = 0;
int g_dirty_writes = 0;
std::atomic<uint64_t> g_disk_epoch{ 0 };
std::atomic<uint64_t> g_index_write_seq{ 0 };

std::string url_hash(const std::string &url) {
	uint64_t h = 14695981039346656037ULL;
	for (unsigned char c : url) {
		h ^= (uint64_t)c;
		h *= 1099511628211ULL;
	}
	char buf[20];
	snprintf(buf, sizeof(buf), "%016llx", (unsigned long long)h);
	return buf;
}

std::string disk_file_path(const std::string &hash) {
	return platform::data_dir() + "img_" + hash + ".cache";
}

std::string disk_index_path() {
	return platform::data_dir() + "img_cache_index.txt";
}

void save_disk_index() {
	std::string out;
	out.reserve(g_disk_lru.size() * 26);
	for (const DiskRecord &rec : g_disk_lru) {
		out += rec.hash + " " + std::to_string(rec.bytes) + "\n";
	}
	g_dirty_writes = 0;
	const uint64_t epoch = g_disk_epoch.load();
	const uint64_t seq = ++g_index_write_seq;
	const std::string path = disk_index_path();
	http::Request req;
	req.url = "cache://save_index";
	req.priority = -2;
	http::send(
			req,
			nullptr,
			[path, out = std::move(out), epoch, seq](http::Response &) {
				threads::Lock lock(g_index_file_mutex);
				if (g_disk_epoch.load() != epoch || g_index_write_seq.load() != seq) return;
				platform::write_file(path, out);
			});
}

void ensure_disk_index() {
	if (g_disk_loaded) return;
	g_disk_loaded = true;
	std::string text;
	{
		threads::Lock lock(g_index_file_mutex);
		if (!platform::read_file(disk_index_path(), text)) return;
	}
	size_t pos = 0;
	while (pos < text.size()) {
		size_t eol = text.find('\n', pos);
		if (eol == std::string::npos) eol = text.size();
		const std::string line = text.substr(pos, eol - pos);
		pos = eol + 1;
		const size_t sp = line.find(' ');
		if (sp == std::string::npos || sp != 16) continue;
		const std::string h = line.substr(0, sp);
		bool hex_ok = true;
		for (unsigned char ch : h) {
			if (!std::isxdigit(ch)) {
				hex_ok = false;
				break;
			}
		}
		if (!hex_ok) continue;
		const uint32_t sz = (uint32_t)strtoul(line.c_str() + sp + 1, nullptr, 10);
		if (sz > 0 && !g_disk_map.count(h)) {
			g_disk_map[h] = sz;
			g_disk_lru.push_back({ h, sz });
			g_disk_bytes += sz;
		}
	}
}

// Moves an existing cached image to the back of `g_disk_lru` when it is loaded
// into memory (not on every 60Hz frame) so disk I/O is never thrashing.
void touch_disk_lru_on_load(const std::string &hash) {
	if (hash.empty() || g_disk_lru.empty()) return;
	if (g_disk_lru.back().hash == hash) return;
	for (auto it = g_disk_lru.begin(); it != g_disk_lru.end(); ++it) {
		if (it->hash == hash) {
			const DiskRecord rec = *it;
			g_disk_lru.erase(it);
			g_disk_lru.push_back(rec);
			return;
		}
	}
}

void record_disk_entry(const std::string &hash, uint32_t bytes) {
	ensure_disk_index();
	if (bytes == 0) return;
	auto it = g_disk_map.find(hash);
	if (it != g_disk_map.end()) {
		touch_disk_lru_on_load(hash);
		return;
	}
	g_disk_map[hash] = bytes;
	g_disk_lru.push_back({ hash, bytes });
	g_disk_bytes += bytes;
	g_dirty_writes++;
	prune_disk_cache();
	if (g_dirty_writes >= 40) save_disk_index();
}

// Halves the image (2x2 box filter) until it is at most MAX_WIDTH (640px) wide.
void shrink(Decoded &img) {
	while (img.width > MAX_WIDTH && img.width >= 2 && img.height >= 2) {
		const int w = img.width / 2, h = img.height / 2;
		std::vector<uint8_t> out((size_t)w * h * 4);
		for (int y = 0; y < h; y++) {
			const uint8_t *r0 = &img.rgba[(size_t)(2 * y) * img.width * 4];
			const uint8_t *r1 = &img.rgba[(size_t)(2 * y + 1) * img.width * 4];
			uint8_t *o = &out[(size_t)y * w * 4];
			for (int x = 0; x < w; x++) {
				for (int c = 0; c < 4; c++) {
					o[x * 4 + c] = (uint8_t)((r0[x * 8 + c] + r0[x * 8 + 4 + c] + r1[x * 8 + c] + r1[x * 8 + 4 + c] + 2) / 4);
				}
			}
		}
		img.width = w;
		img.height = h;
		img.rgba.swap(out);
	}
}

// Generates a heavily blurred miniature RGBA buffer (20x12, <1 KB in RAM) for
// anti-spoiler episode thumbnails. Only uploaded to a GL texture if `blurred`
// is actually requested.
void build_blurred(Decoded &img) {
	if (img.width <= 0 || img.height <= 0 || img.rgba.empty()) return;
	const int bw = 20;
	const int bh = std::max(8, std::min(20, (img.height * bw) / std::max(1, img.width)));
	std::vector<uint8_t> cur((size_t)bw * bh * 4);

	for (int y = 0; y < bh; y++) {
		const int sy0 = (y * img.height) / bh;
		const int sy1 = std::max(sy0 + 1, ((y + 1) * img.height) / bh);
		for (int x = 0; x < bw; x++) {
			const int sx0 = (x * img.width) / bw;
			const int sx1 = std::max(sx0 + 1, ((x + 1) * img.width) / bw);
			uint32_t r = 0, g = 0, b = 0, a = 0, cnt = 0;
			const int step_y = std::max(1, (sy1 - sy0) / 4);
			const int step_x = std::max(1, (sx1 - sx0) / 4);
			for (int sy = sy0; sy < sy1; sy += step_y) {
				for (int sx = sx0; sx < sx1; sx += step_x) {
					const uint8_t *p = &img.rgba[((size_t)sy * img.width + sx) * 4];
					r += p[0];
					g += p[1];
					b += p[2];
					a += p[3];
					cnt++;
				}
			}
			uint8_t *dst = &cur[(y * bw + x) * 4];
			if (cnt > 0) {
				dst[0] = (uint8_t)((r / cnt) * 3 / 4);
				dst[1] = (uint8_t)((g / cnt) * 3 / 4);
				dst[2] = (uint8_t)((b / cnt) * 3 / 4);
				dst[3] = (uint8_t)(a / cnt);
			}
		}
	}

	std::vector<uint8_t> tmp(cur.size());
	for (int pass = 0; pass < 3; pass++) {
		for (int y = 0; y < bh; y++) {
			for (int x = 0; x < bw; x++) {
				uint32_t r = 0, g = 0, b = 0, a = 0, cnt = 0;
				for (int dy = -1; dy <= 1; dy++) {
					const int ny = std::clamp(y + dy, 0, bh - 1);
					for (int dx = -1; dx <= 1; dx++) {
						const int nx = std::clamp(x + dx, 0, bw - 1);
						const uint8_t *p = &cur[(ny * bw + nx) * 4];
						r += p[0];
						g += p[1];
						b += p[2];
						a += p[3];
						cnt++;
					}
				}
				uint8_t *dst = &tmp[(y * bw + x) * 4];
				dst[0] = (uint8_t)(r / cnt);
				dst[1] = (uint8_t)(g / cnt);
				dst[2] = (uint8_t)(b / cnt);
				dst[3] = (uint8_t)(a / cnt);
			}
		}
		cur.swap(tmp);
	}

	img.blur_width = bw;
	img.blur_height = bh;
	img.blur_rgba.swap(cur);
}

bool scale_rgba(SwsContext *sws, const uint8_t *const src[4], const int src_stride[4],
		int src_height, int width, int height, std::vector<uint8_t> &rgba) {
	// Swscale's SIMD output may extend past a packed row; keep padding per row and at the end.
	const int row_bytes = width * 4;
	const int stride = (row_bytes + 31) & ~31;
	std::vector<uint8_t> padded((size_t)stride * height + AV_INPUT_BUFFER_PADDING_SIZE);
	uint8_t *dst[4] = { padded.data(), nullptr, nullptr, nullptr };
	const int dst_stride[4] = { stride, 0, 0, 0 };
	if (sws_scale(sws, src, src_stride, 0, src_height, dst, dst_stride) != height) return false;
	if (stride == row_bytes) {
		padded.resize((size_t)row_bytes * height);
		rgba.swap(padded);
	} else {
		rgba.resize((size_t)row_bytes * height);
		for (int y = 0; y < height; ++y)
			memcpy(rgba.data() + (size_t)y * row_bytes, padded.data() + (size_t)y * stride, row_bytes);
	}
	return true;
}

// WebP, which stb_image can't read (metahub serves newer posters as WebP):
// FFmpeg's decoder takes the whole RIFF file as one packet.
// Guarded by threads::codec_mutex() because avcodec_open2 and sws_getContext are not thread-safe across worker threads.
bool decode_webp(const std::string &data, Decoded &out, bool full_res) {
	if (data.size() < 12 || memcmp(data.data(), "RIFF", 4) != 0 || memcmp(data.data() + 8, "WEBP", 4) != 0) return false;
	threads::Lock lock(threads::codec_mutex());
	const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_WEBP);
	if (!codec) return false;
	AVCodecContext *ctx = avcodec_alloc_context3(codec);
	AVPacket *packet = av_packet_alloc();
	AVFrame *frame = av_frame_alloc();
	auto cleanup = util::scope_exit([&] {
		av_frame_free(&frame);
		av_packet_free(&packet);
		avcodec_free_context(&ctx);
	});
	bool ok = false;
	if (ctx && packet && frame) {
		ctx->thread_count = 1;
		ctx->max_pixels = MAX_PIXELS;
		if (avcodec_open2(ctx, codec, nullptr) == 0 && av_new_packet(packet, (int)data.size()) == 0) {
			memcpy(packet->data, data.data(), data.size());
			int err = avcodec_send_packet(ctx, packet);
			if (err == 0) err = avcodec_receive_frame(ctx, frame);
			if (err == AVERROR(EAGAIN) && avcodec_send_packet(ctx, nullptr) == 0) err = avcodec_receive_frame(ctx, frame);
			const int w = frame->width, h = frame->height;
			const bool res_ok = size_ok(w, h) && (!full_res || (w >= 1920 && h >= 800));
			if (err == 0 && res_ok) {
				int target_w = w;
				int target_h = h;
				if (full_res) {
					// Pre-scale oversized 4K wallpapers cleanly so intermediate RGBA stays small (~8-15 MB).
					const double scale = std::max(1920.0 / (double)w, 1080.0 / (double)h);
					if (scale < 1.0) {
						target_w = std::max(1920, (int)(w * scale + 0.5));
						target_h = std::max(1080, (int)(h * scale + 0.5));
					}
				}
				SwsContext *sws = sws_getContext(w, h, (AVPixelFormat)frame->format, target_w, target_h, AV_PIX_FMT_RGBA,
						SWS_BILINEAR, nullptr, nullptr, nullptr);
				if (sws) {
					auto free_sws = util::scope_exit([&] { sws_freeContext(sws); });
					out.width = target_w;
					out.height = target_h;
					ok = scale_rgba(sws, frame->data, frame->linesize, h, target_w, target_h, out.rgba);
				}
			}
		}
	}
	return ok;
}

bool scale_wallpaper_to_1080p(const uint8_t *src_rgba, int src_w, int src_h, Decoded &out, bool fit) {
	if (!src_rgba || src_w < 1920 || src_h < 800) return false;
	const double source_aspect = (double)src_w / (double)src_h;
	const double target_aspect = 16.0 / 9.0;
	int crop_width = src_w;
	int crop_height = src_h;
	int target_width = 1920;
	int target_height = 1080;
	if (fit && source_aspect > target_aspect) {
		target_height = std::max(1, (int)(1920.0 / source_aspect + 0.5));
	} else if (fit) {
		target_width = std::max(1, (int)(1080.0 * source_aspect + 0.5));
	} else if (source_aspect > target_aspect) {
		crop_width = (int)(src_h * target_aspect + 0.5);
	} else if (source_aspect < target_aspect) {
		crop_height = (int)(src_w / target_aspect + 0.5);
	}
	const int crop_x = (src_w - crop_width) / 2;
	const int crop_y = (src_h - crop_height) / 2;
	SwsContext *sws = sws_getContext(crop_width, crop_height, AV_PIX_FMT_RGBA,
			target_width, target_height, AV_PIX_FMT_RGBA, SWS_BICUBIC | SWS_ACCURATE_RND, nullptr, nullptr, nullptr);
	if (!sws) return false;
	auto free_sws = util::scope_exit([&] { sws_freeContext(sws); });
	std::vector<uint8_t> scaled;
	const uint8_t *src[4] = { src_rgba + ((size_t)crop_y * src_w + crop_x) * 4, nullptr, nullptr, nullptr };
	const int src_stride[4] = { src_w * 4, 0, 0, 0 };
	const bool ok = scale_rgba(sws, src, src_stride, crop_height, target_width, target_height, scaled);
	if (!ok) return false;
	out.width = target_width;
	out.height = target_height;
	out.rgba.swap(scaled);
	return true;
}

bool prepare_full_hd_wallpaper(Decoded &img, bool fit) {
	if (img.width < 1920 || img.height < 800 || img.rgba.empty()) return false;
	if (img.width == 1920 && img.height == 1080) return true;
	threads::Lock lock(threads::codec_mutex());
	return scale_wallpaper_to_1080p(img.rgba.data(), img.width, img.height, img, fit);
}

bool looks_like_supported_image(const std::string &raw) {
	if (raw.size() < 12) return false;
	const uint8_t *b = (const uint8_t *)raw.data();
	if (b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return true; // JPEG
	if (b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G' &&
			b[4] == 0x0D && b[5] == 0x0A && b[6] == 0x1A && b[7] == 0x0A) return true; // PNG
	if (memcmp(b, "RIFF", 4) == 0 && memcmp(b + 8, "WEBP", 4) == 0) return true; // WebP
	if (memcmp(b, "GIF8", 4) == 0) return true; // GIF
	if (b[0] == 'B' && b[1] == 'M') return true; // BMP
	return false;
}

bool decode_bytes(const std::string &raw, Decoded &img, std::string &err, bool full_res = false, bool fit = false) {
	if (raw.empty()) {
		err = "empty image data";
		return false;
	}
	if (!looks_like_supported_image(raw)) {
		err = "invalid image header";
		return false;
	}
	try {
		int w = 0, h = 0, n = 0;
		uint8_t *px = nullptr;
		auto free_pixels = util::scope_exit([&] { stbi_image_free(px); });
		bool too_large = false;
		bool too_small_wallpaper = false;
		bool full_res_ready = false;
		{
			// Guard stb_image calls + sws_scale with codec_mutex() so global stb state
			// and FFmpeg swscale contexts are never accessed concurrently across workers.
			threads::Lock lock(threads::codec_mutex());
			const bool stb = stbi_info_from_memory((const stbi_uc *)raw.data(), (int)raw.size(), &w, &h, &n);
			if (stb && !size_ok(w, h)) {
				too_large = true;
			} else if (stb && full_res && (w < 1920 || h < 800)) {
				too_small_wallpaper = true;
			} else if (stb) {
				px = stbi_load_from_memory((const stbi_uc *)raw.data(), (int)raw.size(), &w, &h, &n, 4);
			}
			if (px) {
				if (full_res) {
					full_res_ready = scale_wallpaper_to_1080p(px, w, h, img, fit);
					stbi_image_free(px);
					px = nullptr;
					if (!full_res_ready) {
						err = "wallpaper scale failed";
						return false;
					}
				} else if (w > MAX_WIDTH && w >= 2 && h >= 2) {
					// Perform the first 2x2 downsample directly from stb's allocation so we
					// never hold two full-size copies in heap simultaneously.
					const int hw = w / 2, hh = h / 2;
					img.rgba.resize((size_t)hw * hh * 4);
					for (int y = 0; y < hh; y++) {
						const uint8_t *r0 = px + (size_t)(2 * y) * w * 4;
						const uint8_t *r1 = px + (size_t)(2 * y + 1) * w * 4;
						uint8_t *o = &img.rgba[(size_t)y * hw * 4];
						for (int x = 0; x < hw; x++) {
							for (int c = 0; c < 4; c++) {
								o[x * 4 + c] = (uint8_t)((r0[x * 8 + c] + r0[x * 8 + 4 + c] + r1[x * 8 + c] + r1[x * 8 + 4 + c] + 2) / 4);
							}
						}
					}
					img.width = hw;
					img.height = hh;
					stbi_image_free(px);
					px = nullptr;
				} else {
					img.width = w;
					img.height = h;
					img.rgba.assign(px, px + (size_t)w * h * 4);
					stbi_image_free(px);
					px = nullptr;
				}
			}
		}
		if (too_large) {
			err = "image too large";
			return false;
		}
		if (too_small_wallpaper) {
			err = "wallpaper must be at least 1920x800";
			return false;
		}
		if (!full_res_ready && img.rgba.empty() && !decode_webp(raw, img, full_res)) {
			err = "image decode failed";
			return false;
		}
		if (full_res) {
			if (!full_res_ready && !prepare_full_hd_wallpaper(img, fit)) {
				err = "wallpaper must be at least 1920x800";
				return false;
			}
		} else {
			shrink(img);
			build_blurred(img);
		}
		return true;
	} catch (const std::bad_alloc &) {
		std::vector<uint8_t>().swap(img.rgba);
		std::vector<uint8_t>().swap(img.blur_rgba);
		platform::log("image: allocation failure during decode");
		try { err = "Out of memory"; } catch (const std::bad_alloc &) {}
		return false;
	} catch (const std::exception &e) {
		std::vector<uint8_t>().swap(img.rgba);
		std::vector<uint8_t>().swap(img.blur_rgba);
		err = std::string("image decode error: ") + e.what();
		return false;
	} catch (...) {
		std::vector<uint8_t>().swap(img.rgba);
		std::vector<uint8_t>().swap(img.blur_rgba);
		err = "image decode failed";
		return false;
	}
}

void pump_queue();

void start_network(const std::string &url, const std::string &hash, bool allow_cache_write) {
	http::Request request;
	request.url = url;
	request.max_body = MAX_FILE;
	request.priority = -1;
	const std::string cache_path = disk_file_path(hash);
	http::send(
			request,
			[url, hash](http::Response &res) {
				g_in_flight = std::max(0, g_in_flight - 1);
				auto it = g_entries.find(url);
				if (it != g_entries.end()) it->second.in_flight = false;
				auto decoded = std::static_pointer_cast<Decoded>(res.payload);
				if (!res.ok() || !decoded) {
					if (it != g_entries.end()) it->second.state = State::FAILED;
					pump_queue();
					return;
				}
				if (it != g_entries.end()) {
					it->second.disk_hash = hash;
				}
				if (decoded->saved_disk_bytes > 0) {
					record_disk_entry(hash, decoded->saved_disk_bytes);
				}
				g_pending.emplace_back(url, decoded);
				pump_queue();
			},
			[cache_path, allow_cache_write](http::Response &res) {
				if (!res.ok()) {
					std::string().swap(res.body);
					return;
				}
				auto img = std::make_shared<Decoded>();
				if (!decode_bytes(res.body, *img, res.error)) {
					std::string().swap(res.body);
					return;
				}
				if (allow_cache_write && res.body.size() > 0 && res.body.size() <= MAX_DISK_ITEM_BYTES) {
					threads::Lock lock(g_io_decode_mutex);
					if (platform::write_file(cache_path, res.body)) {
						img->saved_disk_bytes = (uint32_t)res.body.size();
					}
				}
				std::string().swap(res.body);
				res.payload = img;
			});
}

void dispatch_url(const std::string &url) {
	ensure_disk_index();
	const std::string hash = url_hash(url);
	Entry &e = g_entries[url];
	e.in_flight = true;
	e.disk_hash = hash;
	g_in_flight++;

	const bool cache_enabled = theme::image_cache_limit_mb() > 0;
	if (cache_enabled && g_disk_map.count(hash)) {
		touch_disk_lru_on_load(hash);
		const std::string cache_path = disk_file_path(hash);
		http::Request req;
		req.url = "cache://" + hash;
		http::send(
				req,
				[url, hash](http::Response &res) {
					auto decoded = std::static_pointer_cast<Decoded>(res.payload);
					if (!res.ok() || !decoded) {
						// Cached file missing or corrupted: purge stale entry and fall back to network using the same in-flight slot
						auto dit = g_disk_map.find(hash);
						if (dit != g_disk_map.end()) {
							if (g_disk_bytes >= dit->second) g_disk_bytes -= dit->second;
							else g_disk_bytes = 0;
							g_disk_map.erase(dit);
							for (auto lit = g_disk_lru.begin(); lit != g_disk_lru.end(); ++lit) {
								if (lit->hash == hash) {
									g_disk_lru.erase(lit);
									break;
								}
							}
							g_dirty_writes++;
						}
						start_network(url, hash, true);
						return;
					}
					g_in_flight = std::max(0, g_in_flight - 1);
					auto it = g_entries.find(url);
					if (it != g_entries.end()) it->second.in_flight = false;
					g_pending.emplace_back(url, decoded);
					pump_queue();
				},
				[cache_path](http::Response &res) {
					std::string raw;
					{
						threads::Lock lock(g_io_decode_mutex);
						if (!platform::read_file(cache_path, raw) || raw.empty()) {
							res.error = "cache miss";
							return;
						}
					}
					auto img = std::make_shared<Decoded>();
					const bool decoded_ok = decode_bytes(raw, *img, res.error);
					std::string().swap(raw);
					if (!decoded_ok) {
						threads::Lock lock(g_io_decode_mutex);
						platform::remove_file(cache_path);
						return;
					}
					res.payload = img;
				});
		return;
	}
	start_network(url, hash, cache_enabled);
}

void pump_queue() {
	// 1. Prune queued URLs that are no longer visible on screen (not requested in the last 45 frames)
	for (size_t i = 0; i < g_queued_urls.size();) {
		const std::string &u = g_queued_urls[i];
		auto it = g_entries.find(u);
		if (it == g_entries.end() || it->second.state != State::LOADING || it->second.in_flight) {
			g_queued_urls.erase(g_queued_urls.begin() + i);
			continue;
		}
		if (it->second.last_used + 45 < g_frame) {
			g_entries.erase(it);
			g_queued_urls.erase(g_queued_urls.begin() + i);
			continue;
		}
		i++;
	}

	// 2. Dispatch the most recently visible images first up to MAX_IN_FLIGHT
	while (g_in_flight < MAX_IN_FLIGHT && !g_queued_urls.empty()) {
		size_t best_idx = 0;
		uint64_t best_frame = 0;
		for (size_t i = 0; i < g_queued_urls.size(); i++) {
			auto it = g_entries.find(g_queued_urls[i]);
			if (it != g_entries.end() && it->second.last_used >= best_frame) {
				best_frame = it->second.last_used;
				best_idx = i;
			}
		}
		const std::string url = g_queued_urls[best_idx];
		g_queued_urls.erase(g_queued_urls.begin() + best_idx);
		dispatch_url(url);
	}
}

// Loads packaged local `asset://` images synchronously.
bool load_local_asset_immediate(const std::string &url) {
	if (url.rfind("asset://", 0) != 0) return false;
	const std::string rel = url.substr(8);
	std::string raw;
	if (!platform::read_file(platform::asset_path(rel), raw) || raw.empty()) {
		Entry &e = g_entries[url];
		e.state = State::FAILED;
		return true;
	}
	Decoded img;
	std::string err;
	if (!decode_bytes(raw, img, err)) {
		Entry &e = g_entries[url];
		e.state = State::FAILED;
		return true;
	}
	// Create GL texture BEFORE looking up `g_entries[url]` so `trim_vram` can never
	// invalidate a held `Entry &` reference!
	Texture tex = make_texture(img.width, img.height, img.rgba.data());
	if (!tex.valid()) {
		trim_vram(36);
		tex = make_texture(img.width, img.height, img.rgba.data());
	}
	Entry &e = g_entries[url];
	e.last_used = g_frame;
	e.texture = tex;
	e.blur_width = img.blur_width;
	e.blur_height = img.blur_height;
	e.blur_rgba.swap(img.blur_rgba);
	e.state = e.texture.valid() ? State::READY : State::FAILED;
	return true;
}

void enqueue_start(const std::string &url) {
	if (load_local_asset_immediate(url)) return;
	Entry &e = g_entries[url];
	e.state = State::LOADING;
	e.in_flight = false;
	e.last_used = g_frame;
	g_queued_urls.push_back(url);
	pump_queue();
}

void load_full_resolution_from_disk(const std::string &key, const std::string &path,
		const std::string &expected_sha1, bool fit) {
	Entry &entry = g_entries[key];
	entry.state = State::LOADING;
	entry.in_flight = true;
	http::Request request;
	request.url = "cache://screensaver-load";
	http::send(request,
			[key](http::Response &res) {
				auto it = g_entries.find(key);
				if (it == g_entries.end()) return;
				it->second.in_flight = false;
				auto decoded = std::static_pointer_cast<Decoded>(res.payload);
				if (!res.ok() || !decoded) {
					it->second.state = State::FAILED;
					platform::log("images: cached full-resolution image %s failed: %s",
							key.c_str(), res.error.empty() ? "decode failed" : res.error.c_str());
					return;
				}
				g_pending.emplace_back(key, decoded);
			},
			[path, expected_sha1, fit](http::Response &res) {
				std::string raw;
				if (!platform::read_file(path, raw) || raw.empty()) {
					res.error = "cached wallpaper unavailable";
					return;
				}
				if (!expected_sha1.empty()) {
					if (!wallpapers::matches_reviewed_bytes(raw, expected_sha1)) {
						res.error = "cached wallpaper does not match reviewed image";
						return;
					}
				}
				auto decoded = std::make_shared<Decoded>();
				const bool decoded_ok = decode_bytes(raw, *decoded, res.error, true, fit);
				std::string().swap(raw);
				if (!decoded_ok) {
					return;
				}
				res.payload = decoded;
			});
}

} // namespace

Texture get(const std::string &url, State *state, bool blurred) {
	if (url.empty()) {
		if (state) *state = State::FAILED;
		return INVALID;
	}
	auto it = g_entries.find(url);
	if (it == g_entries.end()) {
		enqueue_start(url);
		it = g_entries.find(url);
		if (it == g_entries.end()) {
			if (state) *state = State::LOADING;
			return INVALID;
		}
	}
	it->second.last_used = g_frame;
	if (state) *state = it->second.state;
	if (it->second.state != State::READY) return INVALID;
	if (blurred) {
		if (!it->second.blurred_texture.valid() && it->second.blur_width > 0 && it->second.blur_height > 0 &&
				!it->second.blur_rgba.empty()) {
			it->second.blurred_texture = make_texture(it->second.blur_width, it->second.blur_height,
					it->second.blur_rgba.data());
		}
		if (it->second.blurred_texture.valid()) {
			return it->second.blurred_texture;
		}
	}
	return it->second.texture;
}

Texture get_full_resolution(const std::string &key, const std::string &path, State *state,
		const std::string &expected_sha1, bool fit) {
	if (key.empty() || path.empty()) {
		if (state) *state = State::FAILED;
		return INVALID;
	}
	auto it = g_entries.find(key);
	if (it == g_entries.end()) {
		load_full_resolution_from_disk(key, path, expected_sha1, fit);
		it = g_entries.find(key);
	}
	if (it == g_entries.end()) {
		if (state) *state = State::LOADING;
		return INVALID;
	}
	it->second.last_used = g_frame;
	if (state) *state = it->second.state;
	return it->second.state == State::READY ? it->second.texture : INVALID;
}

void release_full_resolution(const std::string &key) {
	auto it = g_entries.find(key);
	if (it == g_entries.end()) return;
	if (it->second.texture.id != 0) glDeleteTextures(1, &it->second.texture.id);
	if (it->second.blurred_texture.id != 0) glDeleteTextures(1, &it->second.blurred_texture.id);
	g_entries.erase(it);
}

void download_full_resolution(const std::string &key, const std::string &url, const std::string &path,
		std::function<void(bool, const std::string &)> on_done, const std::string &expected_sha1) {
	if (key.empty() || url.empty() || path.empty()) {
		if (on_done) on_done(false, "invalid wallpaper download request");
		return;
	}
	auto it = g_entries.find(key);
	if (!can_start_download(it != g_entries.end(),
				it == g_entries.end() ? State::FAILED : it->second.state)) {
		if (on_done) on_done(false, "wallpaper already loading or cached");
		return;
	}
	Entry &entry = g_entries[key];
	entry.state = State::LOADING;
	entry.in_flight = true;
	http::Request request;
	request.url = url;
	request.max_body = MAX_FILE;
	request.priority = -1;
	request.timeout_sec = 30;
	http::send(request,
			[key, on_done = std::move(on_done)](http::Response &res) {
				auto it = g_entries.find(key);
				if (it != g_entries.end()) it->second.in_flight = false;
				auto decoded = std::static_pointer_cast<Decoded>(res.payload);
				if (!res.ok() || !decoded) {
					if (it != g_entries.end()) it->second.state = State::FAILED;
					const std::string error = res.error.empty() ? "wallpaper request failed (HTTP " +
							std::to_string(res.status) + ")" : res.error;
					if (on_done) on_done(false, error);
					return;
				}
				g_entries.erase(key);
				if (on_done) on_done(true, std::string());
			},
			[path, expected_sha1](http::Response &res) {
				if (!res.ok()) return;
				if (!expected_sha1.empty()) {
					if (!wallpapers::matches_reviewed_bytes(res.body, expected_sha1)) {
						res.error = "download does not match reviewed image";
						std::string().swap(res.body);
						return;
					}
				}
				auto decoded = std::make_shared<Decoded>();
				if (!decode_bytes(res.body, *decoded, res.error, true)) {
					std::string().swap(res.body);
					return;
				}
				// Free decoded RGBA right away: download_full_resolution only persists the validated source file to disk.
				std::vector<uint8_t>().swap(decoded->rgba);
				if (!platform::write_file(path, res.body)) {
					std::string().swap(res.body);
					res.error = "could not persist downloaded wallpaper";
					return;
				}
				std::string().swap(res.body);
				res.payload = decoded;
			});
}

Texture first(const std::vector<std::string> &urls, bool blurred) {
	for (size_t i = 0; i < urls.size(); i++) {
		State state = State::FAILED;
		const Texture tex = get(urls[i], &state, blurred);
		if (state == State::READY) {
			return tex;
		}
		if (state == State::LOADING) {
			// While the primary image is downloading, display any fallback URL in the list
			// that is ALREADY decoded in VRAM (e.g. series backdrop while episode thumb loads).
			for (size_t j = i + 1; j < urls.size(); j++) {
				auto it = g_entries.find(urls[j]);
				if (it != g_entries.end() && it->second.state == State::READY) {
					return get(urls[j], nullptr, blurred);
				}
			}
			return INVALID; // wait before starting fallback network requests
		}
	}
	return INVALID;
}

void trim_vram(size_t max_keep) {
	// Drop not-yet-started queued image downloads if trimming aggressively for video playback
	if (max_keep <= 24) {
		for (const std::string &u : g_queued_urls) {
			auto it = g_entries.find(u);
			if (it != g_entries.end() && it->second.state == State::LOADING && !it->second.in_flight) {
				g_entries.erase(it);
			}
		}
		g_queued_urls.clear();
	}

	size_t ready = 0;
	for (auto &kv : g_entries) {
		if (kv.second.state == State::READY) ready++;
	}
	while (ready > max_keep) {
		auto oldest = g_entries.end();
		for (auto it = g_entries.begin(); it != g_entries.end(); ++it) {
			if (it->second.state == State::READY &&
					(oldest == g_entries.end() || it->second.last_used < oldest->second.last_used)) {
				oldest = it;
			}
		}
		if (oldest == g_entries.end()) break;
		if (oldest->second.texture.id != 0) glDeleteTextures(1, &oldest->second.texture.id);
		if (oldest->second.blurred_texture.id != 0) glDeleteTextures(1, &oldest->second.blurred_texture.id);
		g_entries.erase(oldest);
		ready--;
	}
}

void update() {
	g_frame++;
	pump_queue();

	for (int i = 0; i < UPLOADS_PER_FRAME && !g_pending.empty(); i++) {
		auto job = g_pending.front();
		g_pending.pop_front();
		if (g_entries.find(job.first) == g_entries.end()) continue;
		Texture tex = make_texture(job.second->width, job.second->height, job.second->rgba.data());
		if (!tex.valid()) {
			// Piglet VRAM pressure: evict half of cached textures and retry immediately
			trim_vram(MAX_TEXTURES / 2);
			tex = make_texture(job.second->width, job.second->height, job.second->rgba.data());
		}
		auto it = g_entries.find(job.first);
		if (it == g_entries.end()) {
			if (tex.id != 0) glDeleteTextures(1, &tex.id);
			continue;
		}
		Entry &e = it->second;
		e.texture = tex;
		if (!e.texture.valid()) {
			e.state = State::FAILED;
			if (job.first.compare(0, 14, "screensaver://") == 0) {
				platform::log("images: screensaver texture upload failed (%dx%d)",
						job.second->width, job.second->height);
			}
			continue;
		}
		e.blur_width = job.second->blur_width;
		e.blur_height = job.second->blur_height;
		e.blur_rgba.swap(job.second->blur_rgba);
		e.state = State::READY;
	}

	// Evict the least recently used textures beyond MAX_TEXTURES.
	size_t ready = 0;
	for (auto &kv : g_entries) {
		ready += kv.second.state == State::READY;
	}
	while (ready > MAX_TEXTURES) {
		auto oldest = g_entries.end();
		for (auto it = g_entries.begin(); it != g_entries.end(); ++it) {
			if (it->second.state == State::READY && (oldest == g_entries.end() || it->second.last_used < oldest->second.last_used)) {
				oldest = it;
			}
		}
		if (oldest == g_entries.end() || oldest->second.last_used + 2 > g_frame) {
			break; // everything is in use right now
		}
		if (oldest->second.texture.id != 0) glDeleteTextures(1, &oldest->second.texture.id);
		if (oldest->second.blurred_texture.id != 0) glDeleteTextures(1, &oldest->second.blurred_texture.id);
		g_entries.erase(oldest);
		ready--;
	}
	if (g_entries.size() > MAX_TEXTURES * 3) {
		for (auto it = g_entries.begin(); it != g_entries.end() && g_entries.size() > MAX_TEXTURES * 2;) {
			if (it->second.state == State::FAILED && !it->second.in_flight && it->second.last_used + 60 < g_frame) {
				it = g_entries.erase(it);
			} else {
				++it;
			}
		}
	}
}

uint64_t disk_cache_bytes() {
	ensure_disk_index();
	return g_disk_bytes;
}

size_t disk_cache_count() {
	ensure_disk_index();
	return g_disk_lru.size();
}

float disk_cache_usage_ratio() {
	ensure_disk_index();
	const int limit_mb = theme::image_cache_limit_mb();
	if (limit_mb <= 0) return 0.0f;
	const double max_b = (double)limit_mb * 1024.0 * 1024.0;
	return (float)((double)g_disk_bytes / max_b);
}

void prune_disk_cache() {
	ensure_disk_index();
	const int limit_mb = theme::image_cache_limit_mb();
	if (limit_mb <= 0) return;
	const uint64_t max_bytes = (uint64_t)limit_mb * 1024ULL * 1024ULL;
	const uint64_t trigger_bytes = (max_bytes * 95ULL) / 100ULL;
	const uint64_t target_bytes = (max_bytes * 85ULL) / 100ULL;
	if (g_disk_bytes < trigger_bytes && g_disk_lru.size() <= MAX_DISK_ITEMS) {
		return;
	}
	std::vector<std::string> to_remove;
	while (!g_disk_lru.empty() && (g_disk_bytes > target_bytes || g_disk_lru.size() > MAX_DISK_ITEMS)) {
		const DiskRecord old = g_disk_lru.front();
		g_disk_lru.pop_front();
		g_disk_map.erase(old.hash);
		if (g_disk_bytes >= old.bytes) g_disk_bytes -= old.bytes;
		else g_disk_bytes = 0;
		to_remove.push_back(disk_file_path(old.hash));
	}
	if (!to_remove.empty()) {
		const uint64_t epoch = g_disk_epoch.load();
		http::Request req;
		req.url = "cache://prune_disk";
		req.priority = -2;
		http::send(
				req,
				nullptr,
				[to_remove = std::move(to_remove), epoch](http::Response &) {
					if (g_disk_epoch.load() != epoch) return;
					threads::Lock lock(g_io_decode_mutex);
					if (g_disk_epoch.load() != epoch) return;
					for (const std::string &p : to_remove) {
						platform::remove_file(p);
					}
				});
		save_disk_index();
	}
}

bool check_startup_cache_warning(std::string &out_msg, float &out_ratio) {
	if (g_startup_checked) return false;
	g_startup_checked = true;
	ensure_disk_index();
	const int limit_mb = theme::image_cache_limit_mb();
	if (limit_mb <= 0) return false;

	const float ratio = disk_cache_usage_ratio();
	out_ratio = ratio;
	if (ratio >= 0.90f) {
		const double used_mb = g_disk_bytes / (1024.0 * 1024.0);
		const int pct = (int)(ratio * 100.0f + 0.5f);
		char buf[160];
		if (ratio >= 0.95f) {
			prune_disk_cache();
			const double after_mb = g_disk_bytes / (1024.0 * 1024.0);
			snprintf(buf, sizeof(buf),
					"Image Cache Near Full (%d%% \xC2\xB7 %.0f / %d MB) \xE2\x80\x94 Auto-removed oldest/least-viewed images (now %.0f MB)",
					pct, used_mb, limit_mb, after_mb);
		} else {
			snprintf(buf, sizeof(buf),
					"Notice: Image Disk Cache is %d%% Full (%.0f / %d MB) \xE2\x80\x94 Oldest images auto-delete when nearing full",
					pct, used_mb, limit_mb);
		}
		out_msg = buf;
		return true;
	}
	return false;
}

void clear_disk_cache() {
	ensure_disk_index();
	g_disk_epoch++;
	++g_index_write_seq;
	{
		threads::Lock io_lock(g_io_decode_mutex);
		threads::Lock idx_lock(g_index_file_mutex);
		for (const DiskRecord &rec : g_disk_lru) {
			platform::remove_file(disk_file_path(rec.hash));
		}
		platform::remove_file(disk_index_path());
	}
	g_disk_lru.clear();
	g_disk_map.clear();
	g_disk_bytes = 0;
	g_dirty_writes = 0;
}

} // namespace images
