// GitHub Releases auto-update checker & /data/pkg/ streaming downloader for GoldHEN Package Installer.
#pragma once

#include <cstdint>
#include <string>

namespace updater {

enum class State {
	IDLE = 0,
	NOT_CONFIGURED,
	CHECKING,
	UP_TO_DATE,
	AVAILABLE,
	DOWNLOADING,
	READY_TO_INSTALL,
	ERROR
};

struct Status {
	State state = State::IDLE;
	std::string repo_slug;
	std::string current_version;
	std::string latest_tag;
	std::string latest_version;
	std::string release_title;
	std::string release_notes;
	std::string pkg_name;
	std::string pkg_url;
	std::string saved_path;
	std::string error;
	uint64_t downloaded_bytes = 0;
	uint64_t total_bytes = 0;
	bool banner_dismissed = false;
};

// Initializes updater state (call once on startup).
void init();

// Schedules a non-blocking GitHub Releases check (user_initiated bypasses unconfigured silent skip & skip_tag).
void check_now(bool user_initiated = false);

// Downloads the latest release's .pkg asset straight to platform::pkg_download_dir() (/data/pkg/ on PS4).
void start_download();

// Cancels an in-flight PKG download cleanly.
void cancel_download();

// Persists the current latest_tag so startup banner stays quiet until the next release.
void skip_latest_version();

// Dismisses startup banner notification for the current app session.
void dismiss_banner();

// True if a newer non-skipped release is available and not yet dismissed.
bool has_unseen_update();

// Thread-safe snapshot of current update state and progress.
Status status();

// Joins any active download worker cleanly before app exit.
void shutdown();

} // namespace updater
