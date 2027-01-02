#include "core/parallel_work2d.hpp"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>

#include <algorithm>

namespace BlastBullets2D {
using namespace godot;

namespace {
constexpr int MOST_HELPERS = 7;

// Cores besides this one. One stays free for the engine's own threads (sound,
// drawing) where there are more than two.
int spare_cores() {
#ifdef THREADS_ENABLED
	static const int cores = OS::get_singleton()->get_processor_count();
	return std::clamp(cores > 2 ? cores - 2 : cores - 1, 0, MOST_HELPERS);
#else
	return 0;
#endif
}
} // namespace

void ParallelWork2D::help(void *helper) {
	Helper *self = static_cast<Helper *>(helper);
	self->has_started.store(true);
	self->owner->work();
}

void ParallelWork2D::work() {
	while (true) {
		const uint64_t from = next.fetch_add(round_piece);
		if (from >= round_count) {
			return;
		}
		round_call(round_job, (uint32_t)from, (uint32_t)std::min<uint64_t>(from + round_piece, round_count));
	}
}

bool ParallelWork2D::begin_round(uint32_t count, uint32_t piece, int helpers, Call call, const void *job) {
	helpers = std::min(helpers, spare_cores());
	WorkerThreadPool *pool = helpers > 0 ? WorkerThreadPool::get_singleton() : nullptr;
	if (pool == nullptr) {
		return false;
	}
	// A helper of the last round that has not even started yet: every worker is
	// busy, so more of them would not start either.
	for (int k = 0; k < posted; ++k) {
		if (!pool->is_task_completed(crew[k].task)) {
			return false;
		}
	}
	finish();
	if (crew.empty()) {
		crew = std::vector<Helper>(MOST_HELPERS);
	}
	round_call = call;
	round_job = job;
	round_count = count;
	round_piece = piece;
	next.store(0);
	for (; posted < helpers; ++posted) {
		Helper &h = crew[posted];
		h.owner = this;
		h.has_started.store(false);
		h.task = pool->add_native_task(&ParallelWork2D::help, &h, true);
	}
	return true;
}

// Nothing is left to take. Whoever took a piece has started, and is waited for;
// who starts from now on finds nothing and never touches the job.
void ParallelWork2D::end_round() {
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	int waiting = 0;
	for (int k = 0; k < posted; ++k) {
		if (crew[k].has_started.load()) {
			pool->wait_for_task_completion(crew[k].task);
		} else {
			crew[waiting++].task = crew[k].task;
		}
	}
	posted = waiting;
}

void ParallelWork2D::finish() {
	for (int k = 0; k < posted; ++k) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(crew[k].task);
	}
	posted = 0;
}

} // namespace BlastBullets2D
