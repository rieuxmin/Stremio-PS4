#include "range_reader.h"

#include "../core/json.h"
#include "../platform/platform.h"
#include "urls.h"

#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <new>

#if defined(STREMIO_RANGE_TEST_HOOKS)
void range_test_before_work_lock(int worker);
#endif

namespace {
const uint64_t BLOCK = 1024 * 1024;
const uint64_t BEHIND = 2;  // blocks kept behind it (small backward seeks)
const int RETRIES = 6;
const uint64_t RECYCLE_EVERY_BLOCKS = 512; // recycle kept-alive connection every ~512 MiB per worker

std::string query_param(const std::string &url, const std::string &key) {
	const std::string pat1 = "?" + key + "=", pat2 = "&" + key + "=";
	size_t pos = url.find(pat1);
	if (pos == std::string::npos) pos = url.find(pat2);
	if (pos == std::string::npos) return "";
	pos += key.size() + 2;
	const size_t end = url.find_first_of("&#", pos);
	return url.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

std::string resolve_imdb_trailer_mp4(const std::string &imdb_id) {
	if (imdb_id.size() < 3 || imdb_id.compare(0, 2, "tt") != 0) return "";
	http::Request req;
	req.method = "POST";
	req.url = "https://api.graphql.imdb.com/";
	req.headers = {
		"Content-Type: application/json",
		"Accept: application/json",
		"x-imdb-client-name: imdb-web-next"
	};
	req.body = "{\"query\":\"{ title(id: \\\"" + imdb_id + "\\\") { primaryVideos(first: 8) { edges { node { contentType { displayName { value } } playbackURLs { displayName { value } videoMimeType url } } } } } }\"}";
	http::Response res = http::perform(req);
	if (!res.ok()) return "";
	const Json j = Json::parse(res.body);
	const Json &edges = j["data"]["title"]["primaryVideos"]["edges"];
	std::string best_url;
	int best_score = -1;
	for (const Json &edge : edges.elements()) {
		const Json &node = edge["node"];
		std::string ctype = node["contentType"]["displayName"]["value"].as_string("");
		for (char &c : ctype) c = (char)tolower((unsigned char)c);
		const int type_bonus = ctype.find("trailer") != std::string::npos ? 100
				: (ctype.find("teaser") != std::string::npos ? 50 : 10);
		for (const Json &p : node["playbackURLs"].elements()) {
			const std::string mime = p["videoMimeType"].as_string("");
			const std::string u = p["url"].as_string("");
			if (mime != "MP4" || u.compare(0, 4, "http") != 0) continue;
			const std::string qname = p["displayName"]["value"].as_string("");
			const int qscore = qname.find("1080") != std::string::npos ? 40
					: (qname.find("720") != std::string::npos ? 30
					: (qname.find("480") != std::string::npos ? 20 : 10));
			const int score = type_bonus + qscore;
			if (score > best_score) {
				best_score = score;
				best_url = u;
			}
		}
	}
	return best_url;
}

std::string resolve_youtube_mp4(const std::string &yt_id) {
	if (yt_id.empty()) return "";
	// 1. Try YouTube Innertube Player API (ANDROID_VR & TVHTML5_SIMPLY_EMBEDDED_PLAYER)
	struct Client { const char *name; const char *ver; const char *ua; };
	static const Client clients[] = {
		{ "ANDROID_VR", "1.60.19", "com.google.android.apps.youtube.vr.oculus/1.60.19 (Linux; U; Android 12L; eureka-user Build/SQ3A.220605.009.A1) gzip" },
		{ "TVHTML5_SIMPLY_EMBEDDED_PLAYER", "2.0", "Mozilla/5.0 (PlayStation 4 11.02) AppleWebKit/605.1.15 (KHTML, like Gecko)" }
	};
	for (const Client &cl : clients) {
		http::Request req;
		req.method = "POST";
		req.url = "https://www.youtube.com/youtubei/v1/player?prettyPrint=false";
		req.headers = {
			"Content-Type: application/json",
			std::string("User-Agent: ") + cl.ua
		};
		req.body = std::string("{\"videoId\":\"") + yt_id + "\",\"context\":{\"client\":{\"clientName\":\"" +
				cl.name + "\",\"clientVersion\":\"" + cl.ver + "\",\"hl\":\"en\",\"gl\":\"US\"}}}";
		http::Response res = http::perform(req);
		if (!res.ok()) continue;
		const Json j = Json::parse(res.body);
		std::string best_url;
		int best_w = 0;
		for (const Json &f : j["streamingData"]["formats"].elements()) {
			const std::string mime = f["mimeType"].as_string("");
			const std::string u = f["url"].as_string("");
			const int w = (int)f["width"].as_int(0);
			if (u.compare(0, 4, "http") == 0 && mime.rfind("video/mp4", 0) == 0 && w <= 1920 && w >= best_w) {
				best_w = w;
				best_url = u;
			}
		}
		if (!best_url.empty()) return best_url;
	}
	// 2. Fallback to Piped public API instances for muxed MPEG-4 streams
	static const char *piped_hosts[] = {
		"https://pipedapi.kavin.rocks/streams/",
		"https://api.piped.private.coffee/streams/"
	};
	for (const char *host : piped_hosts) {
		http::Request req;
		req.url = std::string(host) + yt_id;
		http::Response res = http::perform(req);
		if (!res.ok()) continue;
		const Json j = Json::parse(res.body);
		for (const Json &vs : j["videoStreams"].elements()) {
			if (!vs["videoOnly"].as_bool(true) && vs["format"].as_string("") == "MPEG-4") {
				const std::string u = vs["url"].as_string("");
				if (u.compare(0, 4, "http") == 0) return u;
			}
		}
	}
	return "";
}

std::string resolve_indirect_video_url(const std::string &url) {
	const std::string imdb_id = query_param(url, "imdb");
	if (!imdb_id.empty()) {
		const std::string mp4 = resolve_imdb_trailer_mp4(imdb_id);
		if (!mp4.empty()) return mp4;
	}
	std::string yt_id = query_param(url, "v");
	if (yt_id.empty()) {
		const size_t pos = url.find("youtu.be/");
		if (pos != std::string::npos) {
			const size_t start = pos + 9;
			const size_t end = url.find_first_of("?&#/", start);
			yt_id = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
		}
	}
	if (!yt_id.empty()) {
		const std::string mp4 = resolve_youtube_mp4(yt_id);
		if (!mp4.empty()) return mp4;
	}
	return "";
}
} // namespace

RangeReader::RangeReader(const std::string &url, const std::vector<std::string> &headers, bool reduced_buffering)
	: initial_url_(url), initial_headers_(headers), url_(url), headers_(headers),
	  worker_count_(reduced_buffering ? 2 : WORKERS), ahead_(reduced_buffering ? 8 : 24) {
	for (int i = 0; i < WORKERS; i++) {
		workers_[i].reader = this;
		workers_[i].index = i;
	}
}

RangeReader::~RangeReader() {
	abort();
	for (Worker &w : workers_) w.thread.join();
}

bool RangeReader::open() {
	started_ = platform::now();
	// Worker 0 connects first (resolving redirects); the others start once
	// the final URL is known, so they don't each go through the redirect.
	if (!workers_[0].thread.start(thread_entry, &workers_[0], 1024 * 1024, "stremio_range0")) {
		fail("Couldn't start the download thread");
		return false;
	}
	{
		threads::Lock lock(mutex_);
		while (!opened_ && error_.empty() && !abort_) arrived_.wait(mutex_);
		if (!opened_) return false;
	}
	for (int i = 1; i < worker_count_; i++) {
		if (!workers_[i].thread.start(thread_entry, &workers_[i], 1024 * 1024, "stremio_range")) {
			platform::log("range: couldn't start worker %d; continuing with fewer connections", i);
		}
	}
	return true;
}

void RangeReader::abort() {
	abort_ = true;
	for (Worker &w : workers_) w.cancel = true;
	threads::Lock lock(mutex_);
	wake_.notify_all();
	arrived_.notify_all();
}

std::string RangeReader::error() {
	threads::Lock lock(mutex_);
	if (worker_exception_) return worker_exception_ == 1 ? "Out of memory" : "Video download worker failed";
	return error_;
}

void RangeReader::fail(const std::string &message) {
	threads::Lock lock(mutex_);
	if (error_.empty()) error_ = message;
	platform::log("range: %s", message.c_str());
	arrived_.notify_all();
}

bool RangeReader::in_window(uint64_t block) const {
	return block + BEHIND >= want_ && block < want_ + ahead_;
}

bool RangeReader::taken(uint64_t block) const {
	for (const Worker &w : workers_) {
		if (w.fetching == block) return true;
	}
	return false;
}

int RangeReader::read(uint64_t pos, uint8_t *buf, int len) {
	if (len <= 0 || pos >= size_) return 0;
	const uint64_t block = pos / BLOCK;
	std::shared_ptr<std::vector<uint8_t>> data;
	{
		threads::Lock lock(mutex_);
		if (want_ != block) {
			want_ = block;
			// Downloads that are no longer useful are dropped (a seek).
			for (Worker &w : workers_) {
				if (w.fetching != UINT64_MAX && !in_window(w.fetching)) w.cancel = true;
			}
			wake_.notify_all();
		}
		double waited_from = 0;
		for (;;) {
			auto it = blocks_.find(block);
			if (it != blocks_.end()) {
				data = it->second;
				break;
			}
			if (abort_ || !error_.empty()) return -1;
			if (waited_from == 0) waited_from = platform::now();
			arrived_.wait(mutex_);
		}
		if (waited_from > 0 && platform::now() - waited_from > 0.2) {
			platform::log("range: waited %.1f s for block %llu", platform::now() - waited_from, (unsigned long long)block);
		}
	}
	const uint64_t offset = pos - block * BLOCK;
	if (offset >= data->size()) return 0;
	const int n = (int)std::min<uint64_t>((uint64_t)len, data->size() - offset);
	memcpy(buf, data->data() + offset, (size_t)n);
	return n;
}

void *RangeReader::thread_entry(void *worker) {
	Worker *w = static_cast<Worker *>(worker);
	try {
		w->reader->download_loop(*w);
	} catch (const std::bad_alloc &) {
		RangeReader *reader = w->reader;
		threads::Lock lock(reader->mutex_);
		if (!reader->abort_) {
			reader->worker_exception_ = 1;
			platform::log("range: allocation failure in worker %d, cached blocks %zu, peak %zu",
					w->index, reader->blocks_.size(), reader->peak_blocks_);
			reader->abort_ = true;
			for (Worker &other : reader->workers_) other.cancel = true;
			reader->wake_.notify_all();
			reader->arrived_.notify_all();
		}
	} catch (...) {
		RangeReader *reader = w->reader;
		threads::Lock lock(reader->mutex_);
		if (!reader->abort_) {
			reader->worker_exception_ = 2;
			platform::log("range: unexpected exception in worker %d", w->index);
			reader->abort_ = true;
			for (Worker &other : reader->workers_) other.cancel = true;
			reader->wake_.notify_all();
			reader->arrived_.notify_all();
		}
	}
	return nullptr;
}

void RangeReader::download_loop(Worker &w) {
	std::string url;
	std::vector<std::string> hdrs;
	{
		threads::Lock lock(mutex_);
		url = url_;
		hdrs = headers_;
	}
	if (w.index == 0 && (url.find("youtube.com/watch") != std::string::npos || url.find("youtu.be/") != std::string::npos)) {
		const std::string resolved = resolve_indirect_video_url(url);
		if (resolved.empty()) {
			fail("No direct MP4 trailer stream found for this title");
			return;
		}
		url = resolved;
		threads::Lock lock(mutex_);
		initial_url_ = resolved;
		url_ = resolved;
		platform::log("range: resolved trailer URL to %s", urls::for_log(url_).c_str());
	}
	std::unique_ptr<http::RangeConnection> conn = http::open_range(url, hdrs);
	std::string err;
	if (w.index == 0) {
		std::vector<uint8_t> probe;
		uint64_t total = 0;
		int status = -1;
		// 1-byte range request: learns the size from Content-Range without
		// committing to downloading the whole file if the server ignores Range.
		for (int p_try = 0; p_try < 2 && !abort_; p_try++) {
			total = 0;
			err.clear();
			status = conn->fetch(0, 0, probe, &total, w.cancel, err);
			if (status == 206 || status == 200) break;
			if (p_try == 0 && !abort_) {
				usleep(250 * 1000);
				conn = http::open_range(url, hdrs);
			}
		}
		if (status < 0) {
			fail(err.empty() ? "Network error" : err);
			return;
		}
		if (status != 206 && status != 200) {
			fail("The server answered HTTP " + std::to_string(status));
			return;
		}
		if (total == 0) {
			fail("The server didn't give the file size");
			return;
		}
		size_ = total;
		threads::Lock lock(mutex_);
		headers_ = urls::redirect_headers(url_, conn->url(), headers_);
		url_ = conn->url();
		url = url_;
		hdrs = headers_;
		platform::log("range: %s: %llu bytes (HTTP %d), %d connections", urls::for_log(url_).c_str(), (unsigned long long)total, status,
				worker_count_);
		opened_ = true;
		arrived_.notify_all();
	}

	const uint64_t blocks_total = (size_ + BLOCK - 1) / BLOCK;
	uint64_t worker_blocks = 0;
	while (!abort_) {
#if defined(STREMIO_RANGE_TEST_HOOKS)
		range_test_before_work_lock(w.index);
#endif
		uint64_t next = UINT64_MAX;
		bool url_changed = false;
		{
			threads::Lock lock(mutex_);
			if (abort_ || !error_.empty()) break;
			// Forget blocks outside the window.
			for (auto it = blocks_.begin(); it != blocks_.end();) {
				it = in_window(it->first) ? std::next(it) : blocks_.erase(it);
			}
			for (uint64_t b = want_; b < want_ + ahead_ && b < blocks_total; b++) {
				if (!blocks_.count(b) && !taken(b)) {
					next = b;
					break;
				}
			}
			if (next == UINT64_MAX) {
				wake_.wait(mutex_);
				continue;
			}
			w.fetching = next;
			w.cancel = false;
			if (url != url_) {
				url = url_;
				hdrs = headers_;
				url_changed = true;
			}
		}
		if (url_changed || worker_blocks >= RECYCLE_EVERY_BLOCKS) {
			conn = http::open_range(url, hdrs);
			worker_blocks = 0;
		}
		auto data = std::make_shared<std::vector<uint8_t>>();
		const uint64_t start = next * BLOCK, end = std::min(start + BLOCK, (uint64_t)size_) - 1;
		const uint64_t expected = end - start + 1;
		int got = -1;
		const double t0 = platform::now();
		for (int attempt = 0; attempt < RETRIES && !abort_ && !w.cancel; attempt++) {
			got = conn->fetch(start, end, *data, nullptr, w.cancel, err);
			if ((got == 206 || (got == 200 && start == 0)) && data->size() == expected) {
				if (conn->url() != url) {
					threads::Lock lock(mutex_);
					headers_ = urls::redirect_headers(url_, conn->url(), hdrs);
					url_ = conn->url();
					url = url_;
					hdrs = headers_;
				}
				break;
			}
			if (got == 200 && start > 0 && attempt == RETRIES - 1) { // range ignored every time: can't seek in this file
				fail("This server doesn't support seeking in the video");
				break;
			}
			if (w.cancel || abort_) break;
			if (got == 206 || got == 200) {
				err = "truncated block (" + std::to_string(data->size()) + "/" + std::to_string(expected) + ")";
			}
			platform::log("range: block %llu attempt %d/%d failed (%d %s), reopening",
					(unsigned long long)next, attempt + 1, RETRIES, got, err.c_str());
			const int wait_ms = std::min(2000, 250 * (attempt + 1));
			for (int waited = 0; waited < wait_ms && !w.cancel && !abort_; waited += 50) {
				usleep(50 * 1000);
			}
			if (w.cancel || abort_) break;
			// Expired signed CDN URL (401/403/404/410) or persistent multi-retry failure:
			// fall back to initial_url_ so debrid/addon resolvers can issue a fresh CDN URL.
			if ((got == 401 || got == 403 || got == 404 || got == 410 || attempt >= 2) && url != initial_url_) {
				threads::Lock lock(mutex_);
				if (url_ == url) {
					url_ = initial_url_;
					headers_ = initial_headers_;
				}
				url = url_;
				hdrs = headers_;
			}
			conn = http::open_range(url, hdrs);
			worker_blocks = 0;
		}
		threads::Lock lock(mutex_);
		w.fetching = UINT64_MAX;
		if (abort_ || !error_.empty()) break;
		if (w.cancel) continue; // the reader moved elsewhere
		if (data->size() != expected) {
			error_ = err.empty() ? "The video download stopped" : err;
			platform::log("range: %s", error_.c_str());
			arrived_.notify_all();
			break;
		}
		worker_blocks++;
		requests_++;
		bytes_ += data->size();
		if (requests_ % 32 == 0) {
			platform::log("range: %llu MB in %.0f s (%.1f MB/s average), last block %.2f s",
					(unsigned long long)(bytes_ >> 20), platform::now() - started_,
					bytes_ / 1048576.0 / std::max(0.001, platform::now() - started_), platform::now() - t0);
		}
		blocks_[next] = data;
		peak_blocks_ = std::max(peak_blocks_, blocks_.size());
		arrived_.notify_all();
		wake_.notify_all(); // another worker may be waiting for work
	}
	if (w.index == 0) {
		threads::Lock lock(mutex_);
		platform::log("range: done after %d requests, %llu bytes, peak %zu cached blocks",
				requests_, (unsigned long long)bytes_, peak_blocks_);
	}
}
