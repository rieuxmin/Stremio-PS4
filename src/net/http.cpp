#include "http.h"

#include "../platform/platform.h"
#include "../platform/threads.h"
#include <exception>
#include <list>
#include <new>

namespace http {
namespace {

const size_t WORKER_STACK = 2 * 1024 * 1024; // 2 MiB stack for libSceHttp + TLS + JSON/image decoding

struct Job {
	Request request;
	Callback on_done;
	Callback on_worker;
	Response response;
};

threads::Mutex g_mutex;
threads::CondVar g_cond;
std::list<std::shared_ptr<Job>> g_queue;
std::list<std::shared_ptr<Job>> g_done;
bool g_started = false;

void *worker(void *) {
	for (;;) {
		std::list<std::shared_ptr<Job>> active;
		{
			threads::Lock lock(g_mutex);
			while (g_queue.empty()) {
				g_cond.wait(g_mutex);
			}
			active.splice(active.begin(), g_queue, g_queue.begin());
		}
		const std::shared_ptr<Job> &job = active.front();
		try {
			if (job->request.cancellation && !job->request.cancellation->try_start()) {
				job->response.error = "cancelled";
			} else if (job->request.url.rfind("cache://", 0) == 0) {
				job->response.status = 200;
			} else {
				job->response = perform(job->request);
			}
			if (job->request.cancellation && job->request.cancellation->cancelled()) {
				job->response.status = 0;
				job->response.error = "cancelled";
				std::string().swap(job->response.body);
				job->response.payload.reset();
			}
			if (job->on_worker) {
				job->on_worker(job->response);
			}
		} catch (const std::bad_alloc &) {
			platform::log("http: worker allocation failure");
			std::string().swap(job->response.body);
			job->response.payload.reset();
			job->response.status = 0;
			try { job->response.error = "Out of memory"; } catch (...) {}
		} catch (const std::exception &e) {
			platform::log("http: worker exception: %s", e.what());
			std::string().swap(job->response.body);
			job->response.payload.reset();
			job->response.status = 0;
			try { job->response.error = "HTTP worker failed"; } catch (...) {}
		} catch (...) {
			platform::log("http: unknown worker exception");
			std::string().swap(job->response.body);
			job->response.payload.reset();
			job->response.status = 0;
			try { job->response.error = "HTTP worker failed"; } catch (...) {}
		}
		threads::Lock lock(g_mutex);
		g_done.splice(g_done.end(), active);
	}
	return nullptr;
}

} // namespace

bool init(int workers) {
	if (g_started) {
		return true;
	}
	if (!backend_init()) {
		platform::log("http: network init failed");
		return false;
	}
	for (int i = 0; i < workers; i++) {
		if (!threads::start(worker, nullptr, WORKER_STACK, "stremio_http")) {
			platform::log("http: failed to start worker %d", i);
			return false;
		}
	}
	g_started = true;
	return true;
}

void send(const Request &request, Callback on_done, Callback on_worker) {
	auto job = std::make_shared<Job>();
	job->request = request;
	job->on_done = std::move(on_done);
	job->on_worker = std::move(on_worker);
	threads::Lock lock(g_mutex);
	auto it = g_queue.begin();
	while (it != g_queue.end() && (*it)->request.priority >= job->request.priority) {
		++it;
	}
	g_queue.insert(it, job);
	g_cond.notify_one();
}

void get(const std::string &url, Callback on_done, Callback on_worker, int priority) {
	Request r;
	r.url = url;
	r.priority = priority;
	send(r, std::move(on_done), std::move(on_worker));
}

void poll() {
	std::list<std::shared_ptr<Job>> done;
	{
		threads::Lock lock(g_mutex);
		done.swap(g_done);
	}
	for (auto &job : done) {
		if (job->on_done) {
			job->on_done(job->response);
		}
	}
}

} // namespace http
