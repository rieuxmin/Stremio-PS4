// Asynchronous HTTP: requests run on worker threads; completion callbacks run
// on the main thread from poll(). Redirects are followed by default, without
// credential headers across origins (see urls.h), and may be disabled per
// request. TLS verification policy is backend-specific.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace http {

// Shared by related requests so consent can cancel every queued transfer.
// A transfer already started cannot be recalled; its response is discarded.
struct CancellationToken {
	std::atomic<bool> cancelled_{ false };

	bool try_start() const { return !cancelled(); }
	void cancel() { cancelled_.store(true, std::memory_order_release); }
	bool cancelled() const { return cancelled_.load(std::memory_order_acquire); }
};

struct Request {
	std::string method = "GET";
	std::string url;
	std::vector<std::string> headers; // "Name: value"
	std::string body;
	bool allow_redirects = true;
	std::shared_ptr<CancellationToken> cancellation;
	size_t max_body = 32 * 1024 * 1024; // larger responses fail ("Response too large")
	int priority = 0; // higher values run ahead of background/artwork requests
	int timeout_sec = 0; // 0 = platform default (connect 8-10s, total/recv 20-30s)
};

struct Response {
	int status = 0;
	std::string body;
	std::string error; // transport error; empty on success
	std::shared_ptr<void> payload; // set by an on_worker step (e.g. decoded image)
	bool ok() const { return error.empty() && status >= 200 && status < 300; }
};

using Callback = std::function<void(Response &)>;

// Starts `workers` worker threads (and the platform network stack).
bool init(int workers);

// Queues a request. `on_worker` (optional) runs on the worker thread after the
// download, e.g. to decode an image; `on_done` runs later on the main thread.
void send(const Request &request, Callback on_done, Callback on_worker = nullptr);

// GET `url` (see send).
void get(const std::string &url, Callback on_done, Callback on_worker = nullptr, int priority = 0);

// Runs finished callbacks. Call once per frame on the main thread.
void poll();

// Platform backend: performs one request synchronously (worker thread).
Response perform(const Request &request);
bool backend_init();

// Byte ranges of one URL over a kept-alive connection, for streaming video
// (see range_reader.h). Synchronous; on PS4 use it from a thread with a large
// stack, the same thread for its whole life.
class RangeConnection {
public:
	virtual ~RangeConnection() = default;
	// Fetches bytes [start, end] into `out`. Returns the HTTP status (206, or
	// 200 when the server ignored the range and sent the file from 0), or < 0
	// on a transport error, described in `error`. `total` (optional) receives
	// the full size (Content-Range, else Content-Length). Gives up early once
	// `cancel` is set.
	virtual int fetch(uint64_t start, uint64_t end, std::vector<uint8_t> &out, uint64_t *total,
			const std::atomic<bool> &cancel, std::string &error) = 0;
	// The URL requested now: the original one until a fetch followed redirects.
	virtual std::string url() const = 0;
};
std::unique_ptr<RangeConnection> open_range(const std::string &url, const std::vector<std::string> &headers);

using DownloadProgress = std::function<void(uint64_t downloaded, uint64_t total)>;
// Streams `url` directly to `dest_path` using ~64KB RAM with redirect & cancel support.
bool download_to_file(const std::string &url, const std::string &dest_path,
		const std::vector<std::string> &headers, const std::atomic<bool> &cancel,
		DownloadProgress on_progress, std::string &error);

} // namespace http
