#include "updater.h"

#include "json.h"
#include "../net/http.h"
#include "../platform/platform.h"
#include "../platform/threads.h"
#include "../ui/theme.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace updater {
namespace {

threads::Mutex g_mutex;
Status g_status;
threads::Thread g_dl_thread;
std::atomic<bool> g_dl_cancel{ false };
std::atomic<bool> g_dl_active{ false };
double g_next_auto_check_at = 0.0;
unsigned g_auto_check_failures = 0;
bool g_check_in_flight = false;
const double AUTO_CHECK_INTERVAL = 6.0 * 60.0 * 60.0;

bool is_placeholder_repo(const std::string &slug) {
	return slug.empty() || slug.find('/') == std::string::npos || slug.find("YOUR_GITHUB_USER") != std::string::npos;
}

std::string strip_v_prefix(std::string s) {
	while (!s.empty() && (s[0] == ' ' || s[0] == 'v' || s[0] == 'V')) {
		s.erase(s.begin());
	}
	return s;
}

std::vector<int> parse_semver(const std::string &ver) {
	std::vector<int> parts(3, 0);
	std::string clean = strip_v_prefix(ver);
	const size_t dash = clean.find_first_of("-+ ");
	if (dash != std::string::npos) clean.resize(dash);
	size_t idx = 0;
	for (size_t i = 0; i < 3 && idx < clean.size(); i++) {
		char *endp = nullptr;
		parts[i] = (int)strtol(clean.c_str() + idx, &endp, 10);
		if (!endp || endp == clean.c_str() + idx) break;
		idx = (size_t)(endp - clean.c_str());
		if (idx < clean.size() && clean[idx] == '.') idx++;
	}
	return parts;
}

bool is_newer_version(const std::string &candidate, const std::string &current) {
	const std::vector<int> a = parse_semver(candidate);
	const std::vector<int> b = parse_semver(current);
	for (size_t i = 0; i < 3; i++) {
		if (a[i] != b[i]) return a[i] > b[i];
	}
	return false;
}

std::string sanitize_filename(const std::string &name) {
	std::string out;
	for (char c : name) {
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
				(c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' || c == ' ') {
			out.push_back(c);
		}
	}
	if (out.empty()) out = "Stremio-PS4-Update.pkg";
	return out;
}

bool verify_ps4_pkg_magic(const std::string &path) {
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return false;
	uint8_t magic[4] = {};
	const size_t n = fread(magic, 1, 4, f);
	fclose(f);
	if (n < 4) return false;
	// PS4 PKG container magic: 0x7F 'C' 'N' 'T'
	return magic[0] == 0x7F && magic[1] == 'C' && magic[2] == 'N' && magic[3] == 'T';
}

struct DownloadJobArgs {
	std::string url;
	std::string dest_path;
	uint64_t expected_size = 0;
};

void *download_worker(void *raw) {
	std::unique_ptr<DownloadJobArgs> args(static_cast<DownloadJobArgs *>(raw));
	std::string err;
	std::vector<std::string> headers = {
		"Accept: application/octet-stream",
		"User-Agent: StremioPS4/" APP_VERSION
	};
	const uint64_t exp_size = args->expected_size;
	const bool ok = http::download_to_file(
			args->url,
			args->dest_path,
			headers,
			g_dl_cancel,
			[exp_size](uint64_t dl, uint64_t total) {
				threads::Lock lock(g_mutex);
				g_status.downloaded_bytes = dl;
				g_status.total_bytes = total > 0 ? total : exp_size;
			},
			err);

	if (ok && !verify_ps4_pkg_magic(args->dest_path)) {
		::remove(args->dest_path.c_str());
		threads::Lock lock(g_mutex);
		g_status.state = State::ERROR;
		g_status.error = "Downloaded file is not a valid PS4 PKG container";
		g_dl_active = false;
		return nullptr;
	}

	{
		threads::Lock lock(g_mutex);
		if (ok) {
			g_status.state = State::READY_TO_INSTALL;
			g_status.saved_path = args->dest_path;
			g_status.error.clear();
			platform::log("updater: saved PKG to %s", args->dest_path.c_str());
		} else {
			g_status.state = g_dl_cancel.load() ? State::AVAILABLE : State::ERROR;
			if (!g_dl_cancel.load()) {
				g_status.error = err.empty() ? "PKG download failed" : err;
				platform::log("updater: download failed (%s)", g_status.error.c_str());
			}
		}
		g_dl_active = false;
	}
	return nullptr;
}

} // namespace

void init() {
	threads::Lock lock(g_mutex);
	g_status = Status{};
	g_next_auto_check_at = 0.0;
	g_auto_check_failures = 0;
	g_check_in_flight = false;
	g_status.current_version = APP_VERSION;
	g_status.repo_slug = theme::update_repo_slug();
	g_status.state = is_placeholder_repo(g_status.repo_slug) ? State::NOT_CONFIGURED : State::IDLE;
}

void check_now(bool user_initiated) {
	const std::string repo = theme::update_repo_slug();
	if (is_placeholder_repo(repo)) {
		threads::Lock lock(g_mutex);
		g_status.repo_slug = repo;
		g_status.state = State::NOT_CONFIGURED;
		if (user_initiated) {
			g_status.error = "Set update_repo=Owner/Repo in ui_scale.cfg or build with STREMIO_GITHUB_REPO";
		}
		return;
	}
	{
		threads::Lock lock(g_mutex);
		if (g_dl_active.load() || g_check_in_flight || g_status.state == State::READY_TO_INSTALL) return;
		if (!user_initiated && platform::now() < g_next_auto_check_at) return;
		g_check_in_flight = true;
		g_status.repo_slug = repo;
		g_status.current_version = APP_VERSION;
		if (user_initiated || g_status.state != State::AVAILABLE) g_status.state = State::CHECKING;
		g_status.error.clear();
		if (user_initiated) g_status.banner_dismissed = false;
	}

	http::Request req;
	req.url = "https://api.github.com/repos/" + repo + "/releases/latest";
	req.priority = 1;
	req.timeout_sec = 12;
	req.headers = {
		"Accept: application/vnd.github+json",
		"User-Agent: StremioPS4/" APP_VERSION
	};

	http::send(req, [user_initiated](http::Response &res) {
		threads::Lock lock(g_mutex);
		g_check_in_flight = false;
		if (g_dl_active.load() || g_status.state == State::READY_TO_INSTALL) return;

		if (!res.ok()) {
			g_auto_check_failures = std::min(g_auto_check_failures + 1, 6u);
			g_next_auto_check_at = platform::now() + std::min(3600.0, 60.0 * (1u << (g_auto_check_failures - 1)));
			if (user_initiated) {
				g_status.state = State::ERROR;
				g_status.error = !res.error.empty() ? res.error : ("GitHub API HTTP " + std::to_string(res.status));
			} else {
				g_status.state = !g_status.pkg_url.empty() &&
						is_newer_version(g_status.latest_version, APP_VERSION) ? State::AVAILABLE : State::IDLE;
			}
			return;
		}

		std::string jerr;
		Json j = Json::parse(res.body, &jerr);
		if (!j.is_object()) {
			g_auto_check_failures = std::min(g_auto_check_failures + 1, 6u);
			g_next_auto_check_at = platform::now() + std::min(3600.0, 60.0 * (1u << (g_auto_check_failures - 1)));
			if (user_initiated) {
				g_status.state = State::ERROR;
				g_status.error = "Invalid GitHub release payload";
			} else {
				g_status.state = !g_status.pkg_url.empty() &&
						is_newer_version(g_status.latest_version, APP_VERSION) ? State::AVAILABLE : State::IDLE;
			}
			return;
		}

		const std::string tag = j["tag_name"].as_string();
		const std::string clean_ver = strip_v_prefix(tag);
		const std::string title = j["name"].as_string();
		const std::string notes = j["body"].as_string();

		std::string pkg_name, pkg_url;
		uint64_t pkg_size = 0;
		const Json &assets = j["assets"];
		if (assets.is_array()) {
			for (size_t i = 0; i < assets.size(); i++) {
				const Json &a = assets[i];
				const std::string aname = a["name"].as_string();
				const std::string aurl = a["browser_download_url"].as_string();
				if (aname.size() >= 4 && aname.compare(aname.size() - 4, 4, ".pkg") == 0 && !aurl.empty()) {
					pkg_name = sanitize_filename(aname);
					pkg_url = aurl;
					pkg_size = (uint64_t)std::max<int64_t>(0, a["size"].as_int(0));
					break;
				}
			}
		}

		const bool newly_discovered = !tag.empty() && tag != g_status.latest_tag;
		g_status.latest_tag = tag;
		g_status.latest_version = clean_ver;
		g_status.release_title = title.empty() ? ("Release " + tag) : title;
		g_status.release_notes = notes;
		g_status.pkg_name = pkg_name;
		g_status.pkg_url = pkg_url;
		g_status.total_bytes = pkg_size;

		if (!tag.empty() && is_newer_version(clean_ver, APP_VERSION) && !pkg_url.empty()) {
			g_status.state = State::AVAILABLE;
			g_status.error.clear();
			if (newly_discovered) g_status.banner_dismissed = false;
			g_auto_check_failures = 0;
			g_next_auto_check_at = platform::now() + AUTO_CHECK_INTERVAL;
			platform::log("updater: new release %s found (%s)", tag.c_str(), pkg_name.c_str());
		} else {
			g_status.state = State::UP_TO_DATE;
			g_status.error.clear();
			g_auto_check_failures = 0;
			g_next_auto_check_at = platform::now() + AUTO_CHECK_INTERVAL;
		}
	});
}

void start_download() {
	std::unique_ptr<DownloadJobArgs> args(new DownloadJobArgs());
	{
		threads::Lock lock(g_mutex);
		if (g_dl_active.load()) return;
		if (g_status.pkg_url.empty()) {
			g_status.state = State::ERROR;
			g_status.error = "No .pkg binary attached to this GitHub release";
			return;
		}
		args->url = g_status.pkg_url;
		args->dest_path = platform::pkg_download_dir() + sanitize_filename(g_status.pkg_name);
		args->expected_size = g_status.total_bytes;

		g_status.state = State::DOWNLOADING;
		g_status.downloaded_bytes = 0;
		g_status.error.clear();
		g_dl_cancel = false;
		g_dl_active = true;
	}
	g_dl_thread.join();
	if (!g_dl_thread.start(&download_worker, args.get(), 2 * 1024 * 1024, "stremio_upd")) {
		threads::Lock lock(g_mutex);
		g_dl_active = false;
		g_status.state = State::ERROR;
		g_status.error = "Could not start update download worker thread";
		return;
	}
	args.release(); // owned by download_worker
}

void cancel_download() {
	g_dl_cancel = true;
}

void skip_latest_version() {
	threads::Lock lock(g_mutex);
	if (!g_status.latest_tag.empty()) {
		theme::set_update_skip_tag(g_status.latest_tag, true);
	}
	g_status.banner_dismissed = true;
}

void dismiss_banner() {
	threads::Lock lock(g_mutex);
	g_status.banner_dismissed = true;
}

bool has_unseen_update() {
	threads::Lock lock(g_mutex);
	if (g_status.state != State::AVAILABLE && g_status.state != State::DOWNLOADING &&
			g_status.state != State::READY_TO_INSTALL) {
		return false;
	}
	if (g_status.banner_dismissed) return false;
	const std::string skip = theme::update_skip_tag();
	return skip.empty() || g_status.latest_tag != skip;
}

Status status() {
	threads::Lock lock(g_mutex);
	return g_status;
}

void shutdown() {
	g_dl_cancel = true;
	g_dl_thread.join();
}

} // namespace updater
