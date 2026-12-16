#include "../src/net/range_reader.h"

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <new>
#include <stdexcept>
#include <thread>

namespace {
std::atomic<int> failure{0};
std::atomic<bool> release_fetch{false};
std::atomic<int> connections{0};
std::atomic<bool> pause_worker{false}, worker_paused{false}, release_worker{false};
constexpr uint64_t FILE_SIZE = 3 * 1024 * 1024;

class FakeConnection : public http::RangeConnection {
public:
	FakeConnection() { ++connections; }
	~FakeConnection() override { --connections; }
	int fetch(uint64_t start, uint64_t end, std::vector<uint8_t> &out, uint64_t *total,
			const std::atomic<bool> &cancel, std::string &) override {
		if (failure == 1) throw std::bad_alloc();
		if (total) *total = failure == 5 ? 1024 * 1024 : FILE_SIZE;
		if (end > start && (failure == 2 || failure == 3)) {
			while (!release_fetch && !cancel) std::this_thread::sleep_for(std::chrono::milliseconds(1));
			if (failure == 2) throw std::bad_alloc();
			throw std::runtime_error("injected failure");
		}
		out.resize(end - start + 1);
		for (size_t i = 0; i < out.size(); ++i) out[i] = static_cast<uint8_t>((start + i) % 251);
		return 206;
	}
	std::string url() const override { return "https://local-test"; }
};
} // namespace

void range_test_before_work_lock(int worker) {
	if (worker != 0 || !pause_worker) return;
	worker_paused = true;
	while (!release_worker) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

namespace platform {
double now() {
	using namespace std::chrono;
	return duration<double>(steady_clock::now().time_since_epoch()).count();
}
void log(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}
} // namespace platform

namespace http {
std::unique_ptr<RangeConnection> open_range(const std::string &, const std::vector<std::string> &) {
	return std::unique_ptr<RangeConnection>(new FakeConnection());
}
Response perform(const Request &) { return {}; }
} // namespace http

int main() {
	{
		failure = 1;
		RangeReader reader("https://local-test", {});
		if (reader.open() || reader.error() != "Out of memory") return 1;
	}
	if (connections != 0) return 2;
	for (int mode : {2, 3}) {
		failure = mode;
		release_fetch = false;
		{
			RangeReader reader("https://local-test", {});
			if (!reader.open()) return 3;
			release_fetch = true;
			uint8_t data[8];
			if (reader.read(0, data, sizeof(data)) != -1) return 4;
			if (reader.error() != (mode == 2 ? "Out of memory" : "Video download worker failed")) return 5;
		}
		if (connections != 0) return 6;
	}
	failure = 5;
	pause_worker = true;
	{
		RangeReader reader("https://local-test", {});
		if (!reader.open()) return 7;
		while (!worker_paused) std::this_thread::sleep_for(std::chrono::milliseconds(1));
		uint8_t data;
		if (reader.read(0, &data, 1) != 1) return 7;
		reader.abort();
		release_worker = true;
	}
	pause_worker = false;
	if (connections != 0) return 7;
	failure = 0;
	{
		RangeReader reader("https://local-test", {});
		if (!reader.open()) return 7;
		uint8_t data[16];
		const uint64_t offset = 2 * 1024 * 1024 + 17;
		if (reader.read(offset, data, sizeof(data)) != sizeof(data)) return 8;
		for (size_t i = 0; i < sizeof(data); ++i) {
			if (data[i] != (offset + i) % 251) return 9;
		}
	}
	return connections == 0 ? 0 : 10;
}
