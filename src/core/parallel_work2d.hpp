#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {

// Pure math over many elements on several processor cores. The calling thread
// always works too and never waits for a helper that has not started: with
// every worker of Godot busy (a level loads) it simply does all of it. Without
// threads (a web export) it is a plain loop.
//
// The job must not call the engine or user code, and must give every element
// its own place to write to: which thread does which piece differs every time.
class ParallelWork2D {
public:
	ParallelWork2D() = default;
	~ParallelWork2D() { finish(); }
	ParallelWork2D(const ParallelWork2D &) = delete;
	ParallelWork2D &operator=(const ParallelWork2D &) = delete;

	// job(from, to) for pieces of [0, count), each element once. `helpers`:
	// threads that are worth waking for it, besides this one.
	template <typename Job>
	void run(uint32_t count, uint32_t piece, int helpers, const Job &job) {
		piece = piece > 0 ? piece : 1;
		if (count <= piece || helpers <= 0 || !begin_round(count, piece, helpers, [](const void *what, uint32_t from, uint32_t to) { (*static_cast<const Job *>(what))(from, to); }, &job)) {
			if (count > 0) {
				job(0, count);
			}
			return;
		}
		work();
		end_round();
	}

private:
	using Call = void (*)(const void *job, uint32_t from, uint32_t to);
	struct Helper {
		ParallelWork2D *owner = nullptr;
		int64_t task = -1;
		std::atomic<bool> has_started{ false };
	};

	bool begin_round(uint32_t count, uint32_t piece, int helpers, Call call, const void *job);
	void end_round();
	// Takes pieces until none is left.
	void work();
	void finish();
	static void help(void *helper);

	std::vector<Helper> crew; // sized once: the pool holds pointers into it
	int posted = 0; // tasks of the last round the pool may still hold
	Call round_call = nullptr;
	const void *round_job = nullptr;
	uint32_t round_count = 0;
	uint32_t round_piece = 1;
	std::atomic<uint64_t> next{ 0 }; // the first element nobody took
};

} // namespace BlastBullets2D
