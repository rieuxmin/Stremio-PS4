#include "../src/core/updater.h"
#include "fakes.h"
#include "test.h"

#include <cstdio>

namespace {
std::string latest_tag;
std::string skip_tag;
bool fail_request = false;

http::Response release_response(const http::Request &) {
	if (fail_request) {
		http::Response response;
		response.error = "offline";
		return response;
	}
	return fake::json("{\"tag_name\":\"" + latest_tag +
			"\",\"name\":\"Release\",\"assets\":[{\"name\":\"Stremio.pkg\","
			"\"browser_download_url\":\"https://example.test/app.pkg\",\"size\":100}]}");
}
} // namespace

namespace theme {
std::string update_repo_slug() { return "owner/repo"; }
std::string update_skip_tag() { return skip_tag; }
void set_update_skip_tag(const std::string &tag, bool) { skip_tag = tag; }
} // namespace theme

namespace platform {
std::string pkg_download_dir() { return "/fake/pkg/"; }
} // namespace platform

namespace http {
bool download_to_file(const std::string &, const std::string &, const std::vector<std::string> &,
		const std::atomic<bool> &, DownloadProgress, std::string &error) {
	error = "download stub";
	return false;
}
} // namespace http

TEST(updater_retries_and_notifies_for_new_releases) {
	fake::reset();
	int major = 0;
	CHECK_EQ(std::sscanf(APP_VERSION, "%d", &major), 1);
	const std::string next_version = std::to_string(major + 1) + ".0.";
	latest_tag = "v" + next_version + "0";
	skip_tag.clear();
	fail_request = false;
	fake::handler = release_response;
	updater::init();

	updater::check_now(false);
	fake::settle();
	CHECK(updater::status().state == updater::State::AVAILABLE);
	CHECK(updater::has_unseen_update());

	updater::dismiss_banner();
	CHECK(!updater::has_unseen_update());

	fake::now += 6.0 * 60.0 * 60.0;
	latest_tag = "v" + next_version + "1";
	updater::check_now(false);
	fake::settle();
	CHECK(updater::has_unseen_update());
	CHECK_EQ(updater::status().latest_version, next_version + "1");

	fake::now += 6.0 * 60.0 * 60.0;
	fail_request = true;
	updater::check_now(false);
	fake::settle();
	CHECK(updater::status().state == updater::State::AVAILABLE);
	const size_t requests_after_failure = fake::requests.size();
	updater::check_now(false);
	CHECK_EQ(fake::requests.size(), requests_after_failure);

	updater::shutdown();
}
