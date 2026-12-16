// PS4 platform (OpenOrbis homebrew): Piglet GPU context, DualShock 4 input,
// precompiled shaders, logging and files. Supports FW 5.05-11.02+ (verified on 11.02).

#include "platform.h"
#include "threads.h"

#include "../render/gl.h"

#include <orbis/ImeDialog.h>
#include <orbis/Pad.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>

#include <cstdarg>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// Only callable once libSceGnmDriver is loaded (see load_gnm_driver).
extern "C" int32_t gnm_submit_done() __asm__("sceGnmSubmitDone");
bool g_gnm_loaded = false;

// SceSystemServiceStatus (Sony SDK layout; the OpenOrbis header has no
// signature). Padded generously.
struct SystemServiceStatus {
	int32_t event_count;
	bool system_ui_overlaid;
	bool in_background;
	bool cpu_mode7_normal;
	bool live_streaming;
	bool out_of_vr_area;
	uint8_t reserved[251];
};
extern "C" int32_t system_service_get_status(SystemServiceStatus *status) __asm__("sceSystemServiceGetStatus");
extern "C" int32_t system_service_hide_splash(void) __asm__("sceSystemServiceHideSplashScreen");
extern "C" int32_t common_dialog_initialize(void) __asm__("sceCommonDialogInitialize");
bool g_system_service = false;
bool g_common_dialog_inited = false;

namespace {

const char *LOG_PATH = "/data/stremio_ps4.log";
const char *PREV_LOG_PATH = "/data/stremio_ps4.prev.log";
// Standard HDMI 1080p60 scanout period (59.94 Hz = 1001 / 60000 s).
const double FRAME_SECONDS = 1001.0 / 60000.0;

FILE *g_log = nullptr;
EGLDisplay g_display = EGL_NO_DISPLAY;
EGLSurface g_surface = EGL_NO_SURFACE;
EGLContext g_context = EGL_NO_CONTEXT;
int g_width = 1920, g_height = 1080;
int g_pad = -1;
double g_next_present = 0.0;

// Table exported by libScePrecompiledShaders (layout from the OpenOrbis
// Piglet sample).
struct PrecompiledShader {
	char *ident;
	unsigned char hash[16];
	uint64_t len;
	unsigned char *code;
};
extern "C" PrecompiledShader scePrecompiledShaderEntries[];
std::map<std::string, PrecompiledShader *> g_shaders;

GLuint load_binary(GLenum type, const char *name) {
	std::string key = name;
	auto it = g_shaders.find(key);
	if (it == g_shaders.end()) {
		const char *slash = strrchr(name, '/');
		if (slash) {
			key = slash + 1;
			it = g_shaders.find(key);
		}
	}
	if (it == g_shaders.end()) {
		platform::log("precompiled shader %s not found", name);
		return 0;
	}
	GLuint sh = glCreateShader(type);
	glShaderBinary(1, &sh, 0, it->second->code, (GLsizei)it->second->len);
	if (glGetError() != GL_NO_ERROR) {
		platform::log("glShaderBinary(%s) failed", name);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}

int load_sprx(const char *filename) {
	const char *sandbox = sceKernelGetFsSandboxRandomWord();
	const std::string rand_prefix = (sandbox && sandbox[0]) ? (std::string("/") + sandbox) : std::string();
	std::vector<std::string> candidates;
	if (!rand_prefix.empty()) {
		candidates.push_back(rand_prefix + "/common/lib/" + filename);
		candidates.push_back(rand_prefix + "/priv/lib/" + filename);
	}
	candidates.push_back(std::string("/system/common/lib/") + filename);
	candidates.push_back(std::string("/system/priv/lib/") + filename);

	int last_rc = -1;
	for (const std::string &path : candidates) {
		int start_rc = 0;
		const int handle = (int)sceKernelLoadStartModule(path.c_str(), 0, nullptr, 0, nullptr, &start_rc);
		if (handle >= 0) {
			platform::log("sprx: loaded %s -> 0x%08X", path.c_str(), handle);
			return handle;
		}
		last_rc = handle;
	}
	platform::log("sprx: failed to load %s (last=0x%08X)", filename, last_rc);
	return last_rc;
}

std::vector<uint16_t> utf8_to_utf16(const std::string &utf8, size_t max_units) {
	std::vector<uint16_t> out;
	out.reserve(std::min<size_t>(utf8.size(), max_units) + 1);
	size_t i = 0;
	while (i < utf8.size()) {
		uint32_t cp = 0xFFFD;
		const unsigned char b0 = (unsigned char)utf8[i];
		if (b0 < 0x80) {
			cp = b0;
			i += 1;
		} else if ((b0 & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
			const unsigned char b1 = (unsigned char)utf8[i + 1];
			if ((b1 & 0xC0) == 0x80) {
				cp = ((uint32_t)(b0 & 0x1F) << 6) | (uint32_t)(b1 & 0x3F);
				if (cp < 0x80) cp = 0xFFFD;
				i += 2;
			} else {
				i += 1;
			}
		} else if ((b0 & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
			const unsigned char b1 = (unsigned char)utf8[i + 1];
			const unsigned char b2 = (unsigned char)utf8[i + 2];
			if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
				cp = ((uint32_t)(b0 & 0x0F) << 12) | ((uint32_t)(b1 & 0x3F) << 6) | (uint32_t)(b2 & 0x3F);
				if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
				i += 3;
			} else {
				i += 1;
			}
		} else if ((b0 & 0xF8) == 0xF0 && i + 3 < utf8.size()) {
			const unsigned char b1 = (unsigned char)utf8[i + 1];
			const unsigned char b2 = (unsigned char)utf8[i + 2];
			const unsigned char b3 = (unsigned char)utf8[i + 3];
			if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
				cp = ((uint32_t)(b0 & 0x07) << 18) | ((uint32_t)(b1 & 0x3F) << 12) |
						((uint32_t)(b2 & 0x3F) << 6) | (uint32_t)(b3 & 0x3F);
				if (cp < 0x10000 || cp > 0x10FFFF) cp = 0xFFFD;
				i += 4;
			} else {
				i += 1;
			}
		} else {
			i += 1;
		}
		if (cp == 0) continue;
		if (cp <= 0xFFFF) {
			if (out.size() + 1 > max_units) break;
			out.push_back((uint16_t)cp);
		} else {
			if (out.size() + 2 > max_units) break;
			cp -= 0x10000;
			out.push_back((uint16_t)(0xD800 + (cp >> 10)));
			out.push_back((uint16_t)(0xDC00 + (cp & 0x3FF)));
		}
	}
	out.push_back(0);
	return out;
}

std::string utf16_to_utf8(const uint16_t *units, size_t max_units) {
	std::string out;
	if (!units) return out;
	auto append_cp = [&out](uint32_t cp) {
		if (cp <= 0x7F) {
			out.push_back((char)cp);
		} else if (cp <= 0x7FF) {
			out.push_back((char)(0xC0 | (cp >> 6)));
			out.push_back((char)(0x80 | (cp & 0x3F)));
		} else if (cp <= 0xFFFF) {
			out.push_back((char)(0xE0 | (cp >> 12)));
			out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
			out.push_back((char)(0x80 | (cp & 0x3F)));
		} else if (cp <= 0x10FFFF) {
			out.push_back((char)(0xF0 | (cp >> 18)));
			out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
			out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
			out.push_back((char)(0x80 | (cp & 0x3F)));
		}
	};
	for (size_t i = 0; i < max_units && units[i] != 0; i++) {
		uint32_t cp = units[i];
		if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < max_units && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF) {
			cp = 0x10000 + (((cp - 0xD800) << 10) | (units[++i] - 0xDC00));
		} else if (cp >= 0xD800 && cp <= 0xDFFF) {
			cp = 0xFFFD;
		}
		append_cp(cp);
	}
	return out;
}

template <typename Dst, typename Src>
Dst cast_utf16_ptr(Src *ptr) {
	return reinterpret_cast<Dst>(ptr);
}

void cleanup_gpu() {
	if (g_display != EGL_NO_DISPLAY) {
		eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		if (g_context != EGL_NO_CONTEXT) eglDestroyContext(g_display, g_context);
		if (g_surface != EGL_NO_SURFACE) eglDestroySurface(g_display, g_surface);
		eglTerminate(g_display);
	}
	g_context = EGL_NO_CONTEXT;
	g_surface = EGL_NO_SURFACE;
	g_display = EGL_NO_DISPLAY;
}

bool init_gpu() {
	const int piglet = load_sprx("libScePigletv2VSH.sprx");
	const int shaders = load_sprx("libScePrecompiledShaders.sprx");
	platform::log("Piglet module 0x%08X, precompiled shaders module 0x%08X", piglet, shaders);
	if (piglet < 0) {
		return false;
	}
	if (shaders >= 0) {
		for (PrecompiledShader *e = scePrecompiledShaderEntries; e && e->ident; ++e) {
			g_shaders[e->ident] = e;
		}
	}

	struct PglTier {
		uint32_t flags;
		uint32_t sys_mb;
		uint32_t vid_mb;
		uint32_t flex_mb;
		uint32_t unk_0x5C;
	};
	const PglTier tiers[3] = {
		{ ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY | 0x60u, 128, 256, 170, 2 },
		{ ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY, 128, 256, 170, 2 },
		{ ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY, 96, 192, 128, 0 },
	};

	for (int attempt = 0; attempt < 3; attempt++) {
		OrbisPglConfig cfg;
		memset(&cfg, 0, sizeof(cfg));
		cfg.size = sizeof(cfg);
		cfg.flags = tiers[attempt].flags;
		cfg.processOrder = 1;
		// Piglet reserves this as direct memory up front. The OpenOrbis sample's
		// 250 + 512 MB left none for the video decoder (AvPlayer's allocations
		// failed with 0x80020023); the UI needs far less (image cache <= ~150 MB).
		cfg.systemSharedMemorySize = tiers[attempt].sys_mb * 1024 * 1024;
		cfg.videoSharedMemorySize = tiers[attempt].vid_mb * 1024 * 1024;
		cfg.maxMappedFlexibleMemory = tiers[attempt].flex_mb * 1024 * 1024;
		cfg.drawCommandBufferSize = 4 * 1024 * 1024;
		cfg.lcueResourceBufferSize = 2 * 1024 * 1024;
		cfg.dbgPosCmd_0x40 = g_width;
		cfg.dbgPosCmd_0x44 = g_height;
		cfg.unk_0x5C = tiers[attempt].unk_0x5C;

		if (!scePigletSetConfigurationVSH(&cfg)) {
			platform::log("scePigletSetConfigurationVSH failed (attempt %d/3, flags=0x%X)",
					attempt + 1, tiers[attempt].flags);
			sceKernelUsleep(250 * 1000);
			continue;
		}
		g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
		EGLint major = 0, minor = 0;
		if (g_display == EGL_NO_DISPLAY || !eglInitialize(g_display, &major, &minor)) {
			platform::log("EGL init failed 0x%X (attempt %d/3)", eglGetError(), attempt + 1);
			cleanup_gpu();
			sceKernelUsleep(250 * 1000);
			continue;
		}
		eglBindAPI(EGL_OPENGL_ES_API);
		const EGLint attribs[] = { EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
			EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE };
		EGLConfig config;
		EGLint n = 0;
		if (!eglChooseConfig(g_display, attribs, &config, 1, &n) || n < 1) {
			platform::log("no EGL config (attempt %d/3)", attempt + 1);
			cleanup_gpu();
			sceKernelUsleep(250 * 1000);
			continue;
		}
		static OrbisPglWindow window;
		memset(&window, 0, sizeof(window));
		uint32_t *win_words = reinterpret_cast<uint32_t *>(&window);
		win_words[0] = 0;
		win_words[1] = (uint32_t)g_width;
		win_words[2] = (uint32_t)g_height;
		const EGLint window_attribs[] = { EGL_RENDER_BUFFER, EGL_BACK_BUFFER, EGL_NONE };
		g_surface = eglCreateWindowSurface(g_display, config, &window, window_attribs);
		const EGLint context_attribs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
		g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, context_attribs);
		if (g_surface == EGL_NO_SURFACE || g_context == EGL_NO_CONTEXT || !eglMakeCurrent(g_display, g_surface, g_surface, g_context)) {
			platform::log("EGL surface/context failed 0x%X (attempt %d/3)", eglGetError(), attempt + 1);
			cleanup_gpu();
			sceKernelUsleep(250 * 1000);
			continue;
		}
		// with vsync on, eglSwapBuffers blocks forever on Piglet (must follow eglMakeCurrent)
		if (!eglSwapInterval(g_display, 0)) {
			platform::log("eglSwapInterval(0) failed 0x%X", (unsigned)eglGetError());
		}
		EGLint surf_w = 0, surf_h = 0, render_buf = 0;
		eglQuerySurface(g_display, g_surface, EGL_WIDTH, &surf_w);
		eglQuerySurface(g_display, g_surface, EGL_HEIGHT, &surf_h);
		eglQuerySurface(g_display, g_surface, EGL_RENDER_BUFFER, &render_buf);
		GLint vp[4] = {};
		glGetIntegerv(GL_VIEWPORT, vp);
		platform::log("Piglet tier %d/3 ready (sys=%uMB vid=%uMB flex=%uMB unk5C=%u surf=%dx%d buf=0x%X vp=%d,%d,%d,%d), GL_VERSION=%s",
				attempt + 1, tiers[attempt].sys_mb, tiers[attempt].vid_mb, tiers[attempt].flex_mb,
				tiers[attempt].unk_0x5C, (int)surf_w, (int)surf_h, (unsigned)render_buf,
				(int)vp[0], (int)vp[1], (int)vp[2], (int)vp[3], glGetString(GL_VERSION));
		return true;
	}
	return false;
}

// Controller: with the Piglet privileges this app needs, sceUserServiceInitialize
// crashes unless the UserService and Pad modules are loaded first.
bool init_pad() {
	int m_us = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE);
	if (m_us < 0) m_us = load_sprx("libSceUserService.sprx");
	int m_pad = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_PAD);
	if (m_pad < 0) m_pad = load_sprx("libScePad.sprx");
	OrbisUserServiceInitializeParams param;
	memset(&param, 0, sizeof(param));
	param.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
	const int us_rc = sceUserServiceInitialize(&param);
	int user = ORBIS_USER_SERVICE_USER_ID_SYSTEM;
	const int u_rc = sceUserServiceGetInitialUser(&user);
	const int pad_rc = scePadInit();
	g_pad = scePadOpen(user, 0, 0, nullptr);
	if (g_pad < 0 && user != ORBIS_USER_SERVICE_USER_ID_SYSTEM) {
		g_pad = scePadOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, 0, 0, nullptr);
	}
	platform::log("pad: mod us=0x%08X pad=0x%08X init us=0x%08X user=0x%08X(0x%X) pad=0x%08X handle=%d",
			m_us, m_pad, us_rc, u_rc, user, pad_rc, g_pad);
	return g_pad >= 0;
}

threads::Mutex g_dir_mutex;
bool g_dirs_ready = false;
std::string g_data_dir = "/data/stremio_ps4/";
std::string g_pkg_dir = "/data/pkg/";

void ensure_ps4_dirs() {
	threads::Lock lock(g_dir_mutex);
	if (g_dirs_ready) return;
	// Versions named "Stremio TV" used /data/stremio_tv: move it, keeping the
	// session and settings.
	OrbisKernelStat st;
	if (sceKernelStat("/data/stremio_ps4", &st) != 0) sceKernelRename("/data/stremio_tv", "/data/stremio_ps4");
	sceKernelMkdir("/data/stremio_ps4", 0777); // fine if it exists
	sceKernelMkdir("/data/pkg", 0777);

	// Clean any interrupted atomic write temps left behind from a prior run/reinstall.
	static const char *TEMP_FILES[] = {
		"/data/stremio_ps4/session.json.tmp",
		"/data/stremio_ps4/ui_scale.cfg.tmp",
		"/data/stremio_ps4/custom_addons.json.tmp",
		"/data/stremio_ps4/img_cache_index.txt.tmp",
		"/data/stremio_ps4/screensaver_wallpaper.json.tmp",
	};
	for (const char *tmp : TEMP_FILES) {
		::remove(tmp);
	}
	g_dirs_ready = true;
}

} // namespace

namespace platform {

bool init(int width, int height) {
	(void)threads::codec_mutex();
	::remove(PREV_LOG_PATH);
	::rename(LOG_PATH, PREV_LOG_PATH);
	g_log = fopen(LOG_PATH, "w");
	g_width = width;
	g_height = height;
	if (g_width <= 0) g_width = 1920;
	if (g_height <= 0) g_height = 1080;
	log("Stremio PS4 %s starting", APP_VERSION);
	ensure_ps4_dirs();
	// FreeType is a system module that must be loaded before FT_Init_FreeType.
	const int ft_rc = (int)sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL);
	if (ft_rc < 0) load_sprx("libSceFreeType.sprx");
	log("FreeType module: 0x%08X", ft_rc);
	const int ss = (int)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
	int ss_mod = -1;
	if (ss < 0) ss_mod = load_sprx("libSceSystemService.sprx");
	g_system_service = (ss == 0 || ss_mod >= 0);
	log("SystemService module: internal=0x%08X sprx=0x%08X active=%d", ss, ss_mod, g_system_service ? 1 : 0);
	// Controller first (the order of the OpenOrbis input sample), then GPU.
	init_pad(); // the UI still runs (without input) if this fails
	if (!init_gpu()) {
		return false;
	}
	g_next_present = now() + FRAME_SECONDS;
	return true;
}

bool poll(uint32_t &held) {
	held = 0;
	if (g_pad < 0) {
		return true;
	}
	OrbisPadData data;
	memset(&data, 0, sizeof(data));
	if (scePadReadState(g_pad, &data) != 0 || !data.connected) {
		return true;
	}
	const uint32_t b = data.buttons;
	if (b & ORBIS_PAD_BUTTON_UP) held |= BUTTON_UP;
	if (b & ORBIS_PAD_BUTTON_DOWN) held |= BUTTON_DOWN;
	if (b & ORBIS_PAD_BUTTON_LEFT) held |= BUTTON_LEFT;
	if (b & ORBIS_PAD_BUTTON_RIGHT) held |= BUTTON_RIGHT;
	if (b & ORBIS_PAD_BUTTON_CROSS) held |= BUTTON_ACCEPT;
	if (b & ORBIS_PAD_BUTTON_CIRCLE) held |= BUTTON_BACK;
	if (b & ORBIS_PAD_BUTTON_OPTIONS) held |= BUTTON_OPTIONS;
	if (b & ORBIS_PAD_BUTTON_L1) held |= BUTTON_L1;
	if (b & ORBIS_PAD_BUTTON_R1) held |= BUTTON_R1;
	if (b & ORBIS_PAD_BUTTON_L2) held |= BUTTON_L2;
	if (b & ORBIS_PAD_BUTTON_R2) held |= BUTTON_R2;
	if (b & ORBIS_PAD_BUTTON_TRIANGLE) held |= BUTTON_TRIANGLE;
	if (b & ORBIS_PAD_BUTTON_SQUARE) held |= BUTTON_SQUARE;
	// Left stick works like the D-pad.
	const int sx = (int)data.leftStick.x - 128, sy = (int)data.leftStick.y - 128;
	if (sx < -64) held |= BUTTON_LEFT;
	if (sx > 64) held |= BUTTON_RIGHT;
	if (sy < -64) held |= BUTTON_UP;
	if (sy > 64) held |= BUTTON_DOWN;
	return true;
}

bool load_gnm_driver() {
	if (g_gnm_loaded) return true;
	const int handle = load_sprx("libSceGnmDriver.sprx");
	g_gnm_loaded = (handle >= 0);
	return g_gnm_loaded;
}

// Once GnmDriver is loaded the system won't suspend (or close) the app until
// it calls sceGnmSubmitDone, but each call makes the kernel wait for the GPU
// to go idle, which froze playback when done every frame. Closing always
// starts with the app behind the system UI or in the background, so only
// signal then.
void gnm_suspend_check() {
	static int frame = 0;
	static bool away = false;
	if (!g_gnm_loaded || !g_system_service) return;
	if (++frame % 6 == 0) { // ~10 times a second
		SystemServiceStatus st;
		memset(&st, 0, sizeof(st));
		if (system_service_get_status(&st) == 0) {
			const bool now_away = st.system_ui_overlaid || st.in_background;
			if (now_away != away) log("system UI %s (overlaid %d, background %d)", now_away ? "over the app" : "gone",
					st.system_ui_overlaid, st.in_background);
			away = now_away;
		}
	}
	if (away) gnm_submit_done();
}

void present() {
	// Finish all GPU drawing commands first, then pace to a steady 60 Hz boundary
	// right before submitting eglSwapBuffers so the page flip occurs at a locked phase.
	glFinish();
	const double t = now();
	if (t < g_next_present) {
		sceKernelUsleep((uint32_t)((g_next_present - t) * 1e6));
	}
	static bool first_present = true;
	static bool splash_hidden = false;
	static int splash_attempts = 0;
	if (first_present) {
		uint8_t px_center[4] = {}, px_top[4] = {};
		GLint vp[4] = {};
		glGetIntegerv(GL_VIEWPORT, vp);
		glReadPixels(g_width / 2, g_height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px_center);
		glReadPixels(300, g_height > 100 ? g_height - 100 : 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px_top);
		const GLenum pre_gl_err = glGetError();
		platform::log("present: pre-swap center=%02X%02X%02X%02X top=%02X%02X%02X%02X vp=%d,%d,%d,%d pre_gl=0x%X",
				px_center[0], px_center[1], px_center[2], px_center[3],
				px_top[0], px_top[1], px_top[2], px_top[3],
				(int)vp[0], (int)vp[1], (int)vp[2], (int)vp[3], (unsigned)pre_gl_err);
	}
	const EGLBoolean swapped = eglSwapBuffers(g_display, g_surface);
	if (first_present) {
		first_present = false;
		const GLenum gl_err = glGetError();
		if (!swapped) {
			platform::log("present: first eglSwapBuffers failed (egl=0x%X, gl=0x%X)",
					(unsigned)eglGetError(), (unsigned)gl_err);
		} else {
			platform::log("present: first eglSwapBuffers ok (gl=0x%X)", (unsigned)gl_err);
		}
	} else if (!swapped) {
		static bool logged_swap_err = false;
		if (!logged_swap_err) {
			logged_swap_err = true;
			platform::log("present: eglSwapBuffers failed (egl=0x%X)", (unsigned)eglGetError());
		}
	}
	if (g_system_service && !splash_hidden && splash_attempts < 5) {
		splash_attempts++;
		const int32_t hide_rc = system_service_hide_splash();
		if (splash_attempts == 1 || hide_rc >= 0) {
			platform::log("SystemService hide splash (try %d): 0x%08X", splash_attempts, (unsigned)hide_rc);
		}
		if (hide_rc >= 0) splash_hidden = true;
	}
	gnm_suspend_check();
	const double after = now();
	if (after - g_next_present > 2.0 * FRAME_SECONDS) {
		g_next_present = after + FRAME_SECONDS;
	} else {
		g_next_present += FRAME_SECONDS;
	}
}

double now() {
	return sceKernelGetProcessTime() / 1e6;
}

std::string asset_path(const std::string &relative) {
	return "/app0/assets/" + relative;
}

void viewport(int &x, int &y, int &w, int &h) {
	x = 0;
	y = 0;
	w = g_width;
	h = g_height;
}

// Formats into a static buffer under a lock: callers include threads with
// small stacks (system library callbacks).
void log(const char *fmt, ...) {
	static threads::Mutex mutex;
	static char buf[1024];
	threads::Lock lock(mutex);
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	printf("[stremio_ps4] %s\n", buf);
	if (g_log) {
		fprintf(g_log, "%s\n", buf);
		fflush(g_log);
	}
}

unsigned int load_program(const char *vertex_name, const char *fragment_name) {
	GLuint vs = load_binary(GL_VERTEX_SHADER, vertex_name);
	GLuint fs = load_binary(GL_FRAGMENT_SHADER, fragment_name);
	if (!vs || !fs) {
		return 0;
	}
	GLuint prog = glCreateProgram();
	glAttachShader(prog, vs);
	glAttachShader(prog, fs);
	glBindAttribLocation(prog, 0, "aPosition");
	glBindAttribLocation(prog, 1, "aTextureCoord");
	glLinkProgram(prog);
	glDeleteShader(vs);
	glDeleteShader(fs);
	GLint ok = 0;
	glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	if (!ok) {
		log("link %s + %s failed", vertex_name, fragment_name);
		glDeleteProgram(prog);
		return 0;
	}
	return prog;
}

bool should_quit() {
	return false;
}

std::string data_dir() {
	ensure_ps4_dirs();
	return g_data_dir;
}

std::string pkg_download_dir() {
	ensure_ps4_dirs();
	return g_pkg_dir;
}

int64_t unix_time() {
	OrbisKernelTimeval tv;
	if (sceKernelGettimeofday(&tv) != 0) {
		return 1793779200LL + (int64_t)now();
	}
	// Jailbroken PS4 consoles offline from PSN often have an unset/reset CMOS clock (e.g. 1970 or 2020-2023).
	// Ensure unix_time() is never earlier than 2026-11-04T00:00:00Z (1793779200) so ended shows from 2023 aren't marked upcoming.
	if ((int64_t)tv.tv_sec < 1793779200LL) {
		return 1793779200LL + (int64_t)now();
	}
	return (int64_t)tv.tv_sec;
}

bool read_file(const std::string &path, std::string &out) {
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return false;
	out.clear();
	char buf[16384];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
		out.append(buf, n);
	}
	fclose(f);
	return true;
}

bool write_file(const std::string &path, const std::string &data) {
	const std::string tmp = path + ".tmp";
	FILE *f = fopen(tmp.c_str(), "wb");
	if (!f) return false;
	const bool wrote = fwrite(data.data(), 1, data.size(), f) == data.size() && fflush(f) == 0;
	fclose(f);
	if (!wrote) {
		::remove(tmp.c_str());
		return false;
	}
	if (::rename(tmp.c_str(), path.c_str()) != 0) {
		::remove(path.c_str());
		if (::rename(tmp.c_str(), path.c_str()) != 0) {
			::remove(tmp.c_str());
			return false;
		}
	}
	return true;
}

bool remove_file(const std::string &path) {
	return ::remove(path.c_str()) == 0;
}

TextInputResult text_input(const std::string &title, const std::string &initial,
		size_t max_characters, std::string &out) {
	sceSysmoduleLoadModuleInternal(static_cast<OrbisSysModuleInternal>(0x80000018u));
	load_sprx("libSceCommonDialog.sprx");
	if (!g_common_dialog_inited) {
		const int cd_rc = common_dialog_initialize();
		log("ime: sceCommonDialogInitialize -> 0x%08X", (unsigned)cd_rc);
		// 0 = initialized, 0x80B80002 = already initialized
		if (cd_rc == 0 || (uint32_t)cd_rc == 0x80B80002u) {
			g_common_dialog_inited = true;
		}
	}

	const int ime_sys = (int)sceSysmoduleLoadModule(ORBIS_SYSMODULE_IME_DIALOG);
	int ime_sprx = -1;
	if (ime_sys < 0) {
		ime_sprx = load_sprx("libSceImeDialog.sprx");
		if (ime_sprx < 0) {
			log("ime: failed to load keyboard dialog module (sys=0x%08X, sprx=0x%08X)", ime_sys, ime_sprx);
			return TextInputResult::FAILED;
		}
	}

	const size_t limit = std::max<size_t>(1, max_characters);
	std::vector<uint16_t> buffer = utf8_to_utf16(initial, limit);
	buffer.resize(limit + 1, 0);
	const std::vector<uint16_t> title_utf16 = utf8_to_utf16(title, 128);
	const std::vector<uint16_t> placeholder_utf16 = utf8_to_utf16("Enter text", 64);

	int user = ORBIS_USER_SERVICE_USER_ID_SYSTEM;
	sceUserServiceGetInitialUser(&user);
	OrbisImeDialogSetting setting = {};
	setting.userId = (uint32_t)user;
	setting.type = ORBIS_TYPE_DEFAULT;
	setting.maxTextLength = (uint32_t)limit;
	setting.inputTextBuffer = cast_utf16_ptr<decltype(setting.inputTextBuffer)>(buffer.data());
	setting.title = cast_utf16_ptr<decltype(setting.title)>(title_utf16.data());
	setting.placeholder = cast_utf16_ptr<decltype(setting.placeholder)>(placeholder_utf16.data());

	int init_result = sceImeDialogInit(&setting, nullptr);
	if (init_result < 0) {
		// Retry once after terminating any stale previous IME dialog instance.
		sceImeDialogTerm();
		init_result = sceImeDialogInit(&setting, nullptr);
	}
	if (init_result < 0) {
		log("ime: keyboard dialog init failed 0x%08X", init_result);
		return TextInputResult::FAILED;
	}

	while (sceImeDialogGetStatus() == ORBIS_DIALOG_STATUS_RUNNING) {
		if (g_display != EGL_NO_DISPLAY && g_surface != EGL_NO_SURFACE) {
			glFinish();
			eglSwapBuffers(g_display, g_surface);
		}
		gnm_suspend_check();
		sceKernelUsleep(16 * 1000);
	}
	OrbisDialogResult result = {};
	const int result_rc = sceImeDialogGetResult(&result);
	const int term_rc = sceImeDialogTerm();
	if (result_rc < 0 || term_rc < 0) {
		log("ime: keyboard result failed (result=0x%08X term=0x%08X)", result_rc, term_rc);
		return TextInputResult::FAILED;
	}
	if (result.endstatus != ORBIS_DIALOG_OK) return TextInputResult::CANCELLED;
	out = utf16_to_utf8(buffer.data(), limit);
	return TextInputResult::ACCEPTED;
}

} // namespace platform
