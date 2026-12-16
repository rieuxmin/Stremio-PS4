// PS4 HTTP backend: libSceHttp (+ SSL). Must run on a thread with a large
// stack (see http.cpp).
#include "http.h"

#include "../platform/platform.h"
#include "../platform/scope_exit.h"
#include "../platform/threads.h"
#include "urls.h"
#include "http_ps4_tls.h"
#include "http_ps4_policy.h"

#include <stdint.h>
#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>

#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// The OpenOrbis headers only declare these as `void f()`; real signatures:
extern "C" int32_t http_set_auto_redirect(int32_t id, int32_t enable) __asm__("sceHttpSetAutoRedirect");
extern "C" int32_t http_set_recv_timeout(int32_t id, uint32_t usec) __asm__("sceHttpSetRecvTimeOut");
extern "C" int32_t http_set_response_header_max_size(int32_t id, size_t size) __asm__("sceHttpSetResponseHeaderMaxSize");
extern "C" int32_t https_set_ssl_callback(int32_t id,
		int32_t (*cb)(int32_t, uint32_t, void *const *, int32_t, void *), void *user_arg) __asm__("sceHttpsSetSslCallback");

namespace http {

namespace {
int g_http_ctx = -1;
threads::Mutex g_sce_http_mutex;
threads::Mutex g_slot_mutex;
threads::CondVar g_slot_cv;
int g_active_slots = 0;
const int MAX_CONCURRENT_HTTP = 4;
const char *USER_AGENT = "StremioPS4/" APP_VERSION " (https://www.stremio.com; office@stremio.com)";
constexpr uint32_t SCE_NET_ERROR_ECONNREFUSED = 0x8041013Du;

struct HttpSlotGuard {
	HttpSlotGuard() {
		threads::Lock lock(g_slot_mutex);
		while (g_active_slots >= MAX_CONCURRENT_HTTP) {
			g_slot_cv.wait(g_slot_mutex);
		}
		g_active_slots++;
	}
	~HttpSlotGuard() {
		threads::Lock lock(g_slot_mutex);
		if (g_active_slots > 0) g_active_slots--;
		g_slot_cv.notify_one();
	}
};

struct HttpHandles {
	int tpl = -1, conn = -1, req = -1;
	void clear() {
		if (tpl < 0 && conn < 0 && req < 0) return;
		threads::Lock lock(g_sce_http_mutex);
		if (req >= 0) sceHttpDeleteRequest(req);
		if (conn >= 0) sceHttpDeleteConnection(conn);
		if (tpl >= 0) sceHttpDeleteTemplate(tpl);
		req = conn = tpl = -1;
	}
	~HttpHandles() { clear(); }
};

int32_t ssl_verify_cb(int32_t /*ssl_ctx*/, uint32_t verify_err, void *const * /*ssl_cert*/, int32_t /*cert_num*/, void * /*user_arg*/) {
	if (verify_err) {
		static std::atomic<bool> reported{ false };
		if (!reported.exchange(true)) {
			platform::log("http: TLS rejected certificate verification error 0x%08X",
					verify_err);
		}
	}
	return ps4_tls::verification_callback_result(verify_err);
}

void install_strict_ssl_callback(int32_t tpl) {
	const int32_t rc = https_set_ssl_callback(tpl, &ssl_verify_cb, nullptr);
	if (rc < 0) {
		static std::atomic<bool> reported{ false };
		if (!reported.exchange(true)) {
			platform::log("http: sceHttpsSetSslCallback failed (0x%08X); native verification remains enabled",
					(uint32_t)rc);
		}
	}
}

std::string describe(int32_t code, const char *stage = "libSceHttp", const std::string &url = std::string()) {
	char buf[96];
	switch ((uint32_t)code) {
		case 0x80431073: return "HTTP response header too large";
		case 0x80431075: return "secure connection failed (TLS/certificate)";
		case 0x80431076: return "HTTP worker stack too small";
		case 0x80431022: return "out of HTTP memory";
		case SCE_NET_ERROR_ECONNREFUSED:
			if (urls::is_loopback(url)) return "local loopback endpoint refused the connection";
			snprintf(buf, sizeof(buf), "%s: connection refused (0x%08X)", stage, (uint32_t)code);
			return buf;
		case 0x8095F010:
			snprintf(buf, sizeof(buf), "%s: TLS fatal alert (0x%08X)", stage, (uint32_t)code);
			return buf;
		default:
			snprintf(buf, sizeof(buf), "%s: network error 0x%08X", stage, (uint32_t)code);
			return buf;
	}
}

} // namespace

bool backend_init() {
	const int m_net = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
	const int m_ssl = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
	const int m_http = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
	const int net_init = sceNetInit();
	platform::log("http: modules net=0x%08X ssl=0x%08X http=0x%08X sceNetInit=0x%08X",
			m_net, m_ssl, m_http, net_init);
	for (int attempt = 0; attempt < 2; attempt++) {
		const int net_pool = sceNetPoolCreate("stremio_net", 4 * 1024 * 1024, 0);
		const int ssl = sceSslInit(16 * 1024 * 1024);
		g_http_ctx = (net_pool >= 0 && ssl >= 0) ? sceHttpInit(net_pool, ssl, 16 * 1024 * 1024) : -1;
		platform::log("http: attempt %d net pool %d, ssl %d, http ctx %d", attempt + 1, net_pool, ssl, g_http_ctx);
		if (net_pool >= 0 && ssl >= 0 && g_http_ctx >= 0) return true;
		if (g_http_ctx >= 0) {
			sceHttpTerm(g_http_ctx);
			g_http_ctx = -1;
		}
		if (ssl >= 0) sceSslTerm();
		if (net_pool >= 0) sceNetPoolDestroy(net_pool);
		usleep(200 * 1000);
	}
	return false;
}

Response perform(const Request &request) {
	if (g_http_ctx < 0) {
		Response res;
		res.error = "HTTP not initialized";
		return res;
	}
	HttpSlotGuard slot;
	const bool post = request.method == "POST";
	for (int attempt = 0; attempt < 3; attempt++) {
		Response res;
		HttpHandles handles;
		int &tpl = handles.tpl, &conn = handles.conn, &req = handles.req;
		bool retry_tpl = false;
		{
			threads::Lock lock(g_sce_http_mutex);
			tpl = sceHttpCreateTemplate(g_http_ctx, USER_AGENT, ORBIS_HTTP_VERSION_1_1, 1);
			if (tpl < 0) {
				if ((uint32_t)tpl == 0x80431022u && attempt < 2) {
					retry_tpl = true;
				} else {
					res.error = describe(tpl, "sceHttpCreateTemplate", request.url);
					return res;
				}
			} else {
				install_strict_ssl_callback(tpl);
				const int32_t redirect_result =
						http_set_auto_redirect(tpl, request.allow_redirects ? 1 : 0);
				if (!ps4_policy::redirect_configuration_allows_request(
						request.allow_redirects, redirect_result)) {
					res.error = describe(redirect_result, "sceHttpSetAutoRedirect", request.url);
				} else {
					const uint32_t connect_us = request.timeout_sec > 0 ? (uint32_t)std::min(request.timeout_sec, 8) * 1000000u : 8u * 1000000u;
					const uint32_t recv_us = request.timeout_sec > 0 ? (uint32_t)request.timeout_sec * 1000000u : 20u * 1000000u;
					sceHttpSetConnectTimeOut(tpl, connect_us);
					http_set_recv_timeout(tpl, recv_us);
					conn = sceHttpCreateConnectionWithURL(tpl, request.url.c_str(), 1);
					req = conn >= 0 ? sceHttpCreateRequestWithURL(conn, post ? ORBIS_METHOD_POST : ORBIS_METHOD_GET,
														request.url.c_str(), post ? request.body.size() : 0)
										: conn;
					if (req >= 0) {
						http_set_response_header_max_size(req, 64 * 1024);
						for (const std::string &h : request.headers) {
							const size_t colon = h.find(':');
							if (colon != std::string::npos) {
								std::string name = h.substr(0, colon);
								std::string value = h.substr(colon + 1);
								value.erase(0, value.find_first_not_of(' '));
								sceHttpAddRequestHeader(req, name.c_str(), value.c_str(), 0);
							}
						}
					}
				}
			}
		}
		if (retry_tpl) {
			usleep(80 * 1000);
			continue;
		}
		if (!res.error.empty()) return res;
		bool retry_oom = false;
		if (req < 0) {
			if ((uint32_t)req == 0x80431022u && attempt < 2) {
				retry_oom = true;
			} else {
				res.error = describe(req, conn < 0
						? "sceHttpCreateConnectionWithURL"
						: "sceHttpCreateRequestWithURL", request.url);
			}
		} else {
			int rc = sceHttpSendRequest(req, post ? request.body.data() : nullptr, post ? request.body.size() : 0);
			int32_t status = 0;
			const char *stage = "sceHttpSendRequest";
			if (rc >= 0) {
				stage = "sceHttpGetStatusCode";
				rc = sceHttpGetStatusCode(req, &status);
			}
			if (rc < 0) {
				if ((uint32_t)rc == 0x80431022u && attempt < 2) {
					retry_oom = true;
				} else {
					res.error = describe(rc, stage, request.url);
				}
			} else {
				res.status = status;
				std::vector<char> buf(64 * 1024);
				for (;;) {
					const int n = sceHttpReadData(req, buf.data(), (uint32_t)buf.size());
					if (n < 0) {
						res.error = describe(n, "sceHttpReadData", request.url);
						break;
					}
					if (n == 0) {
						break;
					}
					if (res.body.size() + (size_t)n > request.max_body) {
						res.error = "Response too large";
						std::string().swap(res.body);
						break;
					}
					res.body.append(buf.data(), (size_t)n);
				}
			}
		}
		handles.clear();
		if (retry_oom) {
			usleep(80 * 1000);
			continue;
		}
		if (!res.error.empty()) {
			platform::log("http: %s failed (%s)", urls::for_log(request.url).c_str(), res.error.c_str());
		}
		return res;
	}
	platform::log("http: %s failed (out of HTTP memory)", urls::for_log(request.url).c_str());
	Response fallback;
	fallback.error = "out of HTTP memory";
	return fallback;
}

namespace {

uint64_t content_range_total(const char *headers, size_t len) {
	std::string h(headers, len);
	for (char &c : h) c = (char)tolower((unsigned char)c);
	const size_t at = h.find("content-range:");
	if (at == std::string::npos) return 0;
	const size_t slash = h.find('/', at);
	const size_t eol = h.find('\n', at);
	if (slash == std::string::npos || (eol != std::string::npos && slash > eol)) return 0;
	return strtoull(h.c_str() + slash + 1, nullptr, 10);
}

// One template + connection per stream, a request per range.
class SceRange : public RangeConnection {
public:
	SceRange(const std::string &url, const std::vector<std::string> &headers) : url_(url), headers_(headers) {
		if (g_http_ctx < 0) return;
		threads::Lock lock(g_sce_http_mutex);
		tpl_ = sceHttpCreateTemplate(g_http_ctx, USER_AGENT, ORBIS_HTTP_VERSION_1_1, 1);
		if (tpl_ < 0) return;
		install_strict_ssl_callback(tpl_);
		// Redirects are followed by hand, to then request the final URL directly
		// (debrid links go through the add-on's resolver first).
		http_set_auto_redirect(tpl_, 0);
		sceHttpSetConnectTimeOut(tpl_, 15 * 1000 * 1000);
		http_set_recv_timeout(tpl_, 30 * 1000 * 1000);
		conn_ = sceHttpCreateConnectionWithURL(tpl_, url.c_str(), 1);
	}
	~SceRange() override {
		threads::Lock lock(g_sce_http_mutex);
		if (conn_ >= 0) sceHttpDeleteConnection(conn_);
		if (tpl_ >= 0) sceHttpDeleteTemplate(tpl_);
	}

	int fetch(uint64_t start, uint64_t end, std::vector<uint8_t> &out, uint64_t *total, const std::atomic<bool> &cancel,
			std::string &error) override {
		for (int hops = 0; hops < 8; hops++) {
			std::string location;
			const int rc = fetch_once(start, end, out, total, cancel, error, location);
			if (location.empty()) return rc;
			const std::string next = resolve(url_, location);
			headers_ = urls::redirect_headers(url_, next, headers_);
			url_ = next;
			platform::log("range: redirected to %s", urls::for_log(url_).c_str());
			threads::Lock lock(g_sce_http_mutex);
			if (conn_ >= 0) sceHttpDeleteConnection(conn_);
			conn_ = sceHttpCreateConnectionWithURL(tpl_, url_.c_str(), 1);
		}
		error = "Too many redirects";
		return -1;
	}

	std::string url() const override { return url_; }

private:
	// Location relative to the current URL ("/path" or a full URL).
	static std::string resolve(const std::string &base, const std::string &location) {
		if (location.find("://") != std::string::npos) return location;
		const size_t scheme = base.find("://");
		const size_t host_end = base.find('/', scheme == std::string::npos ? 0 : scheme + 3);
		const std::string origin = host_end == std::string::npos ? base : base.substr(0, host_end);
		if (!location.empty() && location[0] == '/') return origin + location;
		const size_t last = base.rfind('/');
		return (last != std::string::npos && last > scheme + 2 ? base.substr(0, last + 1) : origin + "/") + location;
	}

	static std::string header_value(const char *headers, size_t len, const char *name) {
		std::string h = "\n" + std::string(headers, len), lower = h; // "\n" so the first line matches too
		for (char &c : lower) c = (char)tolower((unsigned char)c);
		const size_t at = lower.find(std::string("\n") + name + ":");
		if (at == std::string::npos) return "";
		size_t from = at + strlen(name) + 2;
		while (from < h.size() && h[from] == ' ') from++;
		const size_t eol = h.find_first_of("\r\n", from);
		return h.substr(from, eol == std::string::npos ? std::string::npos : eol - from);
	}

	int fetch_once(uint64_t start, uint64_t end, std::vector<uint8_t> &out, uint64_t *total,
			const std::atomic<bool> &cancel, std::string &error, std::string &location) {
		out.clear();
		if (tpl_ < 0 || conn_ < 0) {
			error = describe(tpl_ < 0 ? tpl_ : conn_, "libSceHttp", url_);
			return -1;
		}
		HttpHandles handles;
		int &req = handles.req;
		int rc = -1;
		int32_t status = 0;
		for (int oom_try = 0; oom_try < 2; oom_try++) {
			{
				threads::Lock lock(g_sce_http_mutex);
				req = sceHttpCreateRequestWithURL(conn_, ORBIS_METHOD_GET, url_.c_str(), 0);
				if (req >= 0) {
					http_set_response_header_max_size(req, 64 * 1024);
					for (const std::string &h : headers_) {
						const size_t colon = h.find(':');
						if (colon == std::string::npos) continue;
						std::string value = h.substr(colon + 1);
						value.erase(0, value.find_first_not_of(' '));
						sceHttpAddRequestHeader(req, h.substr(0, colon).c_str(), value.c_str(), 0);
					}
					char range[64];
					snprintf(range, sizeof(range), "bytes=%llu-%llu", (unsigned long long)start, (unsigned long long)end);
					sceHttpAddRequestHeader(req, "Range", range, 0);
				}
			}
			if (req < 0) {
				if ((uint32_t)req == 0x80431022u && oom_try == 0 && !cancel) {
					usleep(60 * 1000);
					continue;
				}
				error = describe(req, "libSceHttp", url_);
				return req;
			}
			rc = sceHttpSendRequest(req, nullptr, 0);
			status = 0;
			if (rc >= 0) {
				rc = sceHttpGetStatusCode(req, &status);
			}
			if (rc < 0) {
				handles.clear();
				if ((uint32_t)rc == 0x80431022u && oom_try == 0 && !cancel) {
					usleep(60 * 1000);
					continue;
				}
				error = describe(rc, "sceHttpSendRequest", url_);
				return rc;
			}
			break;
		}
		char *headers = nullptr;
		size_t headers_len = 0;
		bool have_headers = false;
		{
			threads::Lock lock(g_sce_http_mutex);
			have_headers = sceHttpGetAllResponseHeaders(req, &headers, &headers_len) >= 0 && headers;
			if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
				if (have_headers) location = header_value(headers, headers_len, "location");
				if (location.empty()) {
					error = "Redirect without a location";
					return -1;
				}
				return status;
			}
			if (total) {
				*total = 0;
				if (have_headers) *total = content_range_total(headers, headers_len);
				if (*total == 0 && status == 200) {
					int32_t type = 0;
					size_t length = 0;
					if (sceHttpGetResponseContentLength(req, &type, &length) >= 0) *total = length;
					if (*total == 0 && have_headers) {
						const std::string cl = header_value(headers, headers_len, "content-length");
						if (!cl.empty()) *total = strtoull(cl.c_str(), nullptr, 10);
					}
				}
			}
		}
		if (status == 206 || status == 200) {
			const uint64_t want = end >= start ? (end - start + 1) : 0;
			out.reserve((size_t)want);
			chunk_.resize(64 * 1024);
			while (out.size() < want && !cancel) {
				const int n = sceHttpReadData(req, chunk_.data(), (uint32_t)chunk_.size());
				if (n < 0) {
					error = describe(n, "sceHttpReadData", url_);
					rc = n;
					break;
				}
				if (n == 0) break;
				const size_t take = std::min<size_t>((size_t)n, (size_t)(want - out.size()));
				out.insert(out.end(), chunk_.data(), chunk_.data() + take);
			}
			if (cancel) {
				error = "cancelled";
				rc = -1;
			} else if (rc >= 0 && out.size() < want) {
				error = "connection closed early";
				rc = -1;
			}
		}
		return rc < 0 ? rc : status;
	}

	std::string url_;
	std::vector<std::string> headers_;
	int tpl_ = -1, conn_ = -1;
	std::vector<uint8_t> chunk_; // heap, not stack
};

} // namespace

std::unique_ptr<RangeConnection> open_range(const std::string &url, const std::vector<std::string> &headers) {
	return std::unique_ptr<RangeConnection>(new SceRange(url, headers));
}

bool download_to_file(const std::string &url, const std::string &dest_path,
		const std::vector<std::string> &headers, const std::atomic<bool> &cancel,
		DownloadProgress on_progress, std::string &error) {
	error.clear();
	if (g_http_ctx < 0) {
		error = "HTTP not initialized";
		return false;
	}
	const std::string part_path = dest_path + ".part";
	std::string cur_url = url;
	std::vector<std::string> cur_headers = headers;

	for (int hops = 0; hops < 8; hops++) {
		if (cancel.load()) {
			error = "Download cancelled";
			return false;
		}
		HttpHandles handles;
		int &tpl = handles.tpl, &conn = handles.conn, &req = handles.req;
		{
			threads::Lock lock(g_sce_http_mutex);
			tpl = sceHttpCreateTemplate(g_http_ctx, USER_AGENT, ORBIS_HTTP_VERSION_1_1, 1);
			if (tpl >= 0) {
				install_strict_ssl_callback(tpl);
				http_set_auto_redirect(tpl, 0);
				sceHttpSetConnectTimeOut(tpl, 15 * 1000 * 1000);
				http_set_recv_timeout(tpl, 45 * 1000 * 1000);
				conn = sceHttpCreateConnectionWithURL(tpl, cur_url.c_str(), 1);
			}
			req = conn >= 0 ? sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, cur_url.c_str(), 0) : conn;
			if (req >= 0) {
				http_set_response_header_max_size(req, 64 * 1024);
				for (const std::string &h : cur_headers) {
					const size_t colon = h.find(':');
					if (colon == std::string::npos) continue;
					std::string val = h.substr(colon + 1);
					val.erase(0, val.find_first_not_of(' '));
					sceHttpAddRequestHeader(req, h.substr(0, colon).c_str(), val.c_str(), 0);
				}
			}
		}

		if (req < 0) {
			error = describe(req < 0 ? req : conn, "libSceHttp", cur_url);
			return false;
		}

		int rc = sceHttpSendRequest(req, nullptr, 0);
		int32_t status = 0;
		if (rc >= 0) rc = sceHttpGetStatusCode(req, &status);
		if (rc < 0) {
			error = describe(rc, "sceHttpSendRequest", cur_url);
			return false;
		}

		if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
			char *raw_hdrs = nullptr;
			size_t hdr_len = 0;
			std::string location;
			{
				threads::Lock lock(g_sce_http_mutex);
				if (sceHttpGetAllResponseHeaders(req, &raw_hdrs, &hdr_len) >= 0 && raw_hdrs) {
					std::string h = "\n" + std::string(raw_hdrs, hdr_len), lower = h;
					for (char &c : lower) c = (char)tolower((unsigned char)c);
					const size_t at = lower.find("\nlocation:");
					if (at != std::string::npos) {
						size_t from = at + 10;
						while (from < h.size() && h[from] == ' ') from++;
						const size_t eol = h.find_first_of("\r\n", from);
						location = h.substr(from, eol == std::string::npos ? std::string::npos : eol - from);
					}
				}
			}
			if (location.empty()) {
				error = "Redirect without Location";
				return false;
			}
			std::string next = location;
			if (next.find("://") == std::string::npos) {
				const size_t sch = cur_url.find("://");
				const size_t host_end = cur_url.find('/', sch == std::string::npos ? 0 : sch + 3);
				const std::string origin = host_end == std::string::npos ? cur_url : cur_url.substr(0, host_end);
				next = (!next.empty() && next[0] == '/') ? (origin + next) : (origin + "/" + next);
			}
			cur_headers = urls::redirect_headers(cur_url, next, cur_headers);
			cur_url = next;
			continue;
		}

		if (status < 200 || status >= 300) {
			char buf[64];
			snprintf(buf, sizeof(buf), "HTTP %d", status);
			error = buf;
			return false;
		}

		uint64_t total_size = 0;
		{
			threads::Lock lock(g_sce_http_mutex);
			int32_t ctype = 0;
			size_t clen = 0;
			if (sceHttpGetResponseContentLength(req, &ctype, &clen) >= 0 && clen > 0) {
				total_size = (uint64_t)clen;
			}
			if (total_size == 0) {
				char *raw_hdrs = nullptr;
				size_t hdr_len = 0;
				if (sceHttpGetAllResponseHeaders(req, &raw_hdrs, &hdr_len) >= 0 && raw_hdrs) {
					std::string h = "\n" + std::string(raw_hdrs, hdr_len), lower = h;
					for (char &c : lower) c = (char)tolower((unsigned char)c);
					const size_t at = lower.find("\ncontent-length:");
					if (at != std::string::npos) {
						size_t from = at + 16;
						while (from < h.size() && h[from] == ' ') from++;
						total_size = strtoull(h.c_str() + from, nullptr, 10);
					}
				}
			}
		}

		FILE *f = fopen(part_path.c_str(), "wb");
		if (!f) {
			error = "Cannot open /data/pkg output file";
			return false;
		}
		bool finalized = false;
		auto cleanup_file = util::scope_exit([&] {
			if (f) fclose(f);
			if (!finalized) ::remove(part_path.c_str());
		});

		std::vector<uint8_t> buf(64 * 1024);
		uint64_t downloaded = 0;
		bool write_ok = true;
		for (;;) {
			if (cancel.load()) {
				error = "Download cancelled";
				write_ok = false;
				break;
			}
			const int n = sceHttpReadData(req, buf.data(), (uint32_t)buf.size());
			if (n < 0) {
				error = describe(n, "sceHttpReadData", cur_url);
				write_ok = false;
				break;
			}
			if (n == 0) break;
			if (fwrite(buf.data(), 1, (size_t)n, f) != (size_t)n) {
				error = "Disk write failed (check PS4 free space)";
				write_ok = false;
				break;
			}
			downloaded += (uint64_t)n;
			if (on_progress) on_progress(downloaded, total_size);
		}
		fclose(f);
		f = nullptr;
		handles.clear();

		if (!write_ok || downloaded < 1024) {
			::remove(part_path.c_str());
			if (error.empty()) error = "Downloaded file too small";
			return false;
		}
		if (total_size > 0 && downloaded != total_size) {
			::remove(part_path.c_str());
			error = "Incomplete download";
			return false;
		}
		::remove(dest_path.c_str());
		if (::rename(part_path.c_str(), dest_path.c_str()) != 0) {
			::remove(part_path.c_str());
			error = "Failed to finalize PKG file";
			return false;
		}
		finalized = true;
		return true;
	}
	error = "Too many redirects";
	return false;
}

} // namespace http
