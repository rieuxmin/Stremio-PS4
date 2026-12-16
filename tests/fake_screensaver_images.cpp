#include "../src/net/images.h"
#include "../src/render/font.h"

namespace fake {
std::string screensaver_loaded_key;
std::string screensaver_expected_sha1;
std::vector<std::string> screensaver_downloads;
bool screensaver_defer_downloads = false;
std::vector<std::function<void(bool, const std::string &)>> screensaver_callbacks;
}

namespace images {
Texture get_full_resolution(const std::string &key, const std::string &, State *state,
		const std::string &expected_sha1, bool) {
	fake::screensaver_loaded_key = key;
	fake::screensaver_expected_sha1 = expected_sha1;
	if (state) *state = State::READY;
	return Texture{1, 1920, 1080, 0};
}

void download_full_resolution(const std::string &, const std::string &url, const std::string &,
		std::function<void(bool, const std::string &)> on_done, const std::string &) {
	fake::screensaver_downloads.push_back(url);
	if (fake::screensaver_defer_downloads) fake::screensaver_callbacks.push_back(std::move(on_done));
	else on_done(false, "offline");
}

void release_full_resolution(const std::string &) {}
} // namespace images

void Renderer::rect(float, float, float, float, const Color &) {}
void Renderer::image(const Texture &, float, float, float, float, float) {}
void Renderer::image_cover(const Texture &, float, float, float, float, float) {}
float Renderer::text(Font &, const std::string &, float, float, const Color &) { return 0; }
float Font::measure(const std::string &) { return 0; }
