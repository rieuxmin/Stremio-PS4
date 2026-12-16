// Stremio PS4: native PS4 client (OpenOrbis homebrew), also buildable on
// desktop with SDL2 for development. See README.md.

#include "core/stremio.h"
#include "core/profiles.h"
#include "core/updater.h"
#include "net/http.h"
#include "net/images.h"
#include "platform/platform.h"
#include "render/font.h"
#include "render/renderer.h"
#include "ui/components.h"
#include "ui/home_screen.h"
#include "ui/login_screen.h"
#include "ui/screensaver.h"
#include "ui/theme.h"

#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {

const int WIDTH = 1920, HEIGHT = 1080;
const int HTTP_WORKERS = 6;
const double REPEAT_DELAY = 0.35, REPEAT_INTERVAL = 0.11;

// Turns held buttons into "pressed this frame" events, with TV-style
// auto-repeat for directions and L2/R2 triggers (for fast-forward/rewind scrubbing).
class InputRepeater {
public:
	uint32_t update(uint32_t held, double now) {
		uint32_t pressed = held & ~previous_;
		const uint32_t repeatable = platform::DIRECTIONS | platform::BUTTON_L2 | platform::BUTTON_R2;
		for (int bit = 0; bit < 32; bit++) {
			const uint32_t b = 1u << bit;
			if (!(repeatable & b)) {
				continue;
			}
			if (pressed & b) {
				next_repeat_[bit] = now + REPEAT_DELAY;
			} else if ((held & b) && now >= next_repeat_[bit]) {
				pressed |= b;
				next_repeat_[bit] = now + REPEAT_INTERVAL;
			}
		}
		previous_ = held;
		return pressed;
	}

private:
	uint32_t previous_ = 0;
	double next_repeat_[32] = {};
};

bool load_fonts(Fonts &f) {
	auto font = [](const char *file) { return platform::asset_path(std::string("fonts/") + file); };
	// Scripts Inter lacks (subtitles and titles), tried in this order; the
	// big CJK font is opened only when a Chinese/Japanese/Korean character
	// shows up.
	std::vector<std::string> fallbacks;
	for (const char *script : { "Arabic", "Hebrew", "Devanagari", "Bengali", "Tamil", "Telugu", "Malayalam", "Kannada",
				 "Gujarati", "Gurmukhi", "Sinhala", "Thai", "Lao", "Khmer", "Myanmar", "Armenian", "Georgian", "Ethiopic" }) {
		fallbacks.push_back(platform::asset_path(std::string("fonts/NotoSans") + script + "-SemiBold.ttf"));
	}
	fallbacks.push_back(platform::asset_path("fonts/NotoSansCJKsc-Medium.ttf"));
	Font::set_fallbacks(fallbacks);
	return f.page_header.load(font("Inter-Bold.ttf"), theme::SIZE_PAGE_HEADER) &&
			f.section.load(font("Inter-SemiBold.ttf"), theme::SIZE_SECTION_HEADER) &&
			f.card_title.load(font("Inter-Medium.ttf"), theme::SIZE_CARD_TITLE) &&
			f.body.load(font("Inter-Regular.ttf"), theme::SIZE_BODY) &&
			f.small.load(font("Inter-Regular.ttf"), theme::SIZE_SMALL) &&
			f.subtitle.load(font("Inter-SemiBold.ttf"), theme::SIZE_SUBTITLE);
}

} // namespace

int main() {
	const double process_start = platform::now();
	if (!platform::init(WIDTH, HEIGHT)) {
		platform::log("platform init failed");
		return 1;
	}
	const double startup_begin = platform::now();
	platform::log("startup: platform init %.1f ms", (startup_begin - process_start) * 1000.0);
	double startup_mark = startup_begin;
	auto log_startup_step = [&](const char *name) {
		const double now = platform::now();
		platform::log("startup: %s %.1f ms", name, (now - startup_mark) * 1000.0);
		startup_mark = now;
	};
	Renderer renderer;
	static Fonts fonts; // large (glyph atlases); keep off the stack
	bool ok = renderer.init(WIDTH, HEIGHT);
	platform::log("renderer init: %d", ok);
	log_startup_step("renderer");
	theme::load_ui_scale();
	profiles::init();
	log_startup_step("settings and profile state");
	ok = ok && http::init(HTTP_WORKERS);
	platform::log("http: %d", ok);
	log_startup_step("HTTP initialization");
	Stremio &s = stremio();
	s.init();
	log_startup_step("session load");
#if defined(STREMIO_DEV)
	if (!s.logged_in() && getenv("STREMIO_PS4_DEMO")) {
		s.start_demo();
	}
#endif
	// Start account requests while the main thread loads fonts. The first Home
	// screen must not issue a second refresh for the same session.
	const int initial_auth_rev = s.auth_rev;
	bool initial_refresh_started = ok && s.logged_in();
	if (initial_refresh_started) s.refresh();
	log_startup_step("initial refresh scheduling");
	ok = ok && load_fonts(fonts);
	platform::log("fonts: %d", ok);
	log_startup_step("fonts");
	if (!ok) {
		platform::log("startup failed");
		for (;;) { // keep the process alive on PS4 so the log can be read
			uint32_t held;
			if (!platform::poll(held) || platform::should_quit()) {
				return 1;
			}
			usleep(16000);
		}
	}

	platform::log("stremio initialized (logged_in=%d)", (int)s.logged_in());
	updater::init();
	log_startup_step("updater initialization");
	platform::log("Stremio PS4 %s", APP_VERSION);
	platform::log("ready");

	// Screen stack: sign-in or Home at the bottom (switched whenever the session
	// changes), with Details and Player pushed on top.
	struct Stack : Navigator {
		std::vector<std::unique_ptr<Screen>> screens;
		std::vector<std::unique_ptr<Screen>> to_push;
		int to_pop = 0;
		std::unique_ptr<Screen> new_root;
		void push(std::unique_ptr<Screen> screen) override { to_push.push_back(std::move(screen)); }
		void pop() override { to_pop++; }
		void replace_root(std::unique_ptr<Screen> screen) override { new_root = std::move(screen); }
		void apply() {
			if (new_root) {
				while (!screens.empty()) screens.pop_back();
				screens.push_back(std::move(new_root));
			}
			for (; to_pop > 0 && screens.size() > 1; to_pop--) screens.pop_back();
			to_pop = 0;
			for (auto &s : to_push) screens.push_back(std::move(s));
			to_push.clear();
		}
		void clear() {
			new_root.reset();
			to_push.clear();
			to_pop = 0;
			while (!screens.empty()) screens.pop_back(); // top first
		}
	} stack;
	int seen_auth_rev = -1;
	int frames = 0;
	InputRepeater input;
	double last = platform::now();
	uint32_t held = 0;

	std::string cache_warn_msg;
	float cache_warn_ratio = 0.0f;
	double cache_warn_timer = images::check_startup_cache_warning(cache_warn_msg, cache_warn_ratio) ? 10.0 : 0.0;
	log_startup_step("first-screen preparation and cache warning");
	const double boot_time = platform::now();
	bool startup_update_checked = false;
	double update_banner_timer = 0.0;
	std::string update_banner_tag;

	while (platform::poll(held) && !platform::should_quit()) {
		const double now = platform::now();
		const double dt = std::min(now - last, 0.1);
		last = now;

		if (!startup_update_checked && frames > 45 && (now - boot_time) >= 1.5) {
			startup_update_checked = true;
			updater::check_now(false);
		} else if (startup_update_checked) {
			updater::check_now(false);
		}

		fonts.apply_scale();
		// Present the initial screen before applying potentially large account
		// responses that finished while fonts were loading.
		if (frames > 0) http::poll();
		images::update();
		s.update(dt);
		if (s.auth_rev != seen_auth_rev) {
			seen_auth_rev = s.auth_rev;
			stack.clear(); // destroy old screens first (stops link polling / playback)
			if (s.logged_in()) {
				stack.screens.push_back(std::unique_ptr<Screen>(new HomeScreen(fonts, stack)));
				if (!initial_refresh_started || s.auth_rev != initial_auth_rev) s.refresh();
			} else {
				stack.screens.push_back(std::unique_ptr<Screen>(new LoginScreen(fonts, stack)));
			}
			initial_refresh_started = false;
		}

		Screen &top = *stack.screens.back();
		uint32_t pressed = input.update(held, now);
		if (screensaver::update(dt, held, pressed, top.prevents_idle_screensaver())) {
			pressed = 0; // consume controller input while screensaver is active or waking
		}
		top.update(dt, pressed);
		renderer.begin_frame(top.backdrop());
		top.draw(renderer);

		if (cache_warn_timer > 0.0 && !cache_warn_msg.empty()) {
			cache_warn_timer = std::max(0.0, cache_warn_timer - dt);
			const float alpha = (float)std::min(1.0, cache_warn_timer * 2.0);
			const float bw = std::min(1560.0f, fonts.body.measure(cache_warn_msg) + theme::S(80));
			const float bh = theme::S(68);
			const float bx = (WIDTH - bw) * 0.5f;
			const float by = theme::S(28);
			renderer.rounded_rect(bx - theme::S(2), by - theme::S(2), bw + theme::S(4), bh + theme::S(4),
					theme::RADIUS_BOX + theme::S(2), theme::WARNING.with_alpha(0.85f * alpha));
			renderer.rounded_rect(bx, by, bw, bh, theme::RADIUS_BOX, theme::BASE_300.with_alpha(0.96f * alpha));
			const float tw = fonts.body.measure(cache_warn_msg);
			renderer.text(fonts.body, cache_warn_msg, bx + (bw - tw) * 0.5f, by + theme::S(41),
					theme::WARNING.with_alpha(alpha));
			// 10-second countdown bar along the bottom of the popup
			const float fill_w = (bw - theme::S(32)) * (float)(cache_warn_timer / 10.0);
			if (fill_w > 2.0f) {
				renderer.rounded_rect(bx + theme::S(16), by + bh - theme::S(10), fill_w, theme::S(4),
						theme::S(2), theme::WARNING.with_alpha(0.75f * alpha));
			}
		}

		if (updater::has_unseen_update() && !screensaver::is_active()) {
			const updater::Status ust = updater::status();
			if (update_banner_tag != ust.latest_tag || update_banner_timer <= 0.0) {
				update_banner_tag = ust.latest_tag;
				update_banner_timer = 10.0;
			}
			if (update_banner_timer > 0.0) {
				update_banner_timer = std::max(0.0, update_banner_timer - dt);
				const std::string msg = "Update v" + ust.latest_version + " available  \xC2\xB7  Settings > Account & Updates";
				const float alpha = (float)std::min(1.0, update_banner_timer * 2.0);
				const float bw = std::min(theme::S(600), fonts.body.measure(msg) + theme::S(72));
				const float bh = theme::S(46);
				const float bx = (WIDTH - bw) * 0.5f;
				const float by = cache_warn_timer > 0.0 ? theme::S(108) : theme::S(24);
				ui::glass_panel(renderer, bx, by, bw, bh, bh * 0.5f, theme::BASE_200, 0.92f * alpha, theme::ACCENT);
				renderer.rounded_rect(bx + theme::S(16), by + (bh - theme::S(10)) * 0.5f, theme::S(10), theme::S(10), theme::S(5),
						theme::ACCENT.with_alpha(alpha));
				renderer.text(fonts.body, fonts.body.ellipsize(msg, bw - theme::S(52)), bx + theme::S(36), by + bh * 0.5f + theme::S(6),
						theme::BASE_CONTENT.with_alpha(alpha));
				if (update_banner_timer <= 0.0) {
					updater::dismiss_banner();
				}
			}
		}

		screensaver::draw(renderer, fonts);

		renderer.end_frame();
		const double first_frame_before_present = frames == 0 ? platform::now() : 0.0;
		platform::present();
		const double first_frame_after_present = frames == 0 ? platform::now() : 0.0;
		stack.apply();
		if (++frames == 1) {
			platform::log("startup: first frame %.1f ms after platform init",
					(first_frame_after_present - startup_begin) * 1000.0);
			platform::log("startup: first frame work %.1f ms; present call %.1f ms; main to present return %.1f ms",
					(first_frame_before_present - boot_time) * 1000.0,
					(first_frame_after_present - first_frame_before_present) * 1000.0,
					(first_frame_after_present - process_start) * 1000.0);
		}
	}
	updater::shutdown();
#if !defined(STREMIO_PS4)
	std::quick_exit(0);
#else
	_exit(0);
#endif
	return 0;
}
