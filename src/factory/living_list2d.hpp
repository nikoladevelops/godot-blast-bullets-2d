#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {

// The volleys (or the lasers) of a factory that are in a life, the first fired
// in front. Whatever acts on bullets walks this list, never the storage list:
// there a reused one stands where it was made once, and a level would play
// differently on a warm pool. What waits in the pool costs nothing here.
// T keeps an `int living_place` for it and its `uint64_t life_number`, which
// grows with every life the factory begins.
template <typename T>
class LivingList2D {
	mutable std::vector<T *> list; // nullptr: left since the last walk
	mutable bool has_gaps = false;
	mutable bool is_mixed_up = false;
	uint64_t newest_life = 0;

	void close_gaps() const {
		size_t kept = 0;
		for (T *one : list) {
			if (one != nullptr) {
				one->living_place = (int)kept;
				list[kept++] = one;
			}
		}
		list.resize(kept);
		has_gaps = false;
	}

	void sort() const {
		std::sort(list.begin(), list.end(), [](const T *a, const T *b) { return a->life_number < b->life_number; });
		for (size_t i = 0; i < list.size(); ++i) {
			list[i]->living_place = (int)i;
		}
		is_mixed_up = false;
	}

public:
	void reserve(size_t count) { list.reserve(count); }

	bool contains(const T &one) const {
		return one.living_place >= 0 && (size_t)one.living_place < list.size() && list[(size_t)one.living_place] == &one;
	}

	// A new volley gets in after what its own attachment callbacks fired: it
	// is older than they are.
	void enter(T &one) {
		if (!contains(one)) {
			one.living_place = (int)list.size();
			list.push_back(&one);
			is_mixed_up = is_mixed_up || one.life_number < newest_life;
			newest_life = std::max(newest_life, one.life_number);
		}
	}

	void leave(T &one) {
		if (contains(one)) {
			list[(size_t)one.living_place] = nullptr;
			one.living_place = -1;
			has_gaps = true;
		}
	}

	void clear() {
		list.clear();
		has_gaps = false;
		is_mixed_up = false;
	}

	// No nullptr in it. Nobody may enter or leave while it is walked: user code
	// runs over a snapshot (BulletFactory2D::snapshot_living_volleys).
	const std::vector<T *> &in_order() const {
		if (has_gaps) {
			close_gaps();
		}
		if (is_mixed_up) {
			sort();
		}
		return list;
	}
};

} // namespace BlastBullets2D
