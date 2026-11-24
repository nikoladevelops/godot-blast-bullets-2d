#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace BlastBullets2D {

// The clash pass's set of touching pairs (one per sweep, the previous one
// kept to tell fresh contacts). Open addressing over a power-of-two table:
// no allocation per pair (a std::unordered_set allocated a node per insert,
// ~250 ns per overlapping pair: two stacked swarms of 2000 cost 1 s a tick).
// Keys are pair hashes; 0 marks an empty slot, so a key of 0 is stored as 1
// (both sweeps map it alike: membership stays consistent).
class ClashPairSet2D {
public:
	// Empties the set. A table far larger than the last use shrinks, so one
	// spike does not cost a huge clear every later sweep.
	void clear() {
		const size_t want = table_for(size_);
		if (table.size() > want * 4) {
			table.assign(want, 0);
		} else if (size_ > 0) {
			std::fill(table.begin(), table.end(), (uint64_t)0);
		}
		size_ = 0;
	}

	bool empty() const { return size_ == 0; }
	size_t size() const { return size_; }

	// True when the key was not in the set yet.
	bool insert(uint64_t key) {
		key = key == 0 ? 1 : key;
		if ((size_ + 1) * 2 > table.size()) {
			grow();
		}
		const size_t mask = table.size() - 1;
		size_t i = (size_t)(spread(key) & mask);
		while (table[i] != 0) {
			if (table[i] == key) {
				return false;
			}
			i = (i + 1) & mask;
		}
		table[i] = key;
		++size_;
		return true;
	}

	bool contains(uint64_t key) const {
		if (size_ == 0) {
			return false;
		}
		key = key == 0 ? 1 : key;
		const size_t mask = table.size() - 1;
		size_t i = (size_t)(spread(key) & mask);
		while (table[i] != 0) {
			if (table[i] == key) {
				return true;
			}
			i = (i + 1) & mask;
		}
		return false;
	}

	void swap(ClashPairSet2D &other) {
		table.swap(other.table);
		std::swap(size_, other.size_);
	}

private:
	std::vector<uint64_t> table;
	size_t size_ = 0;

	static uint64_t spread(uint64_t k) {
		k ^= k >> 33;
		k *= 0xFF51AFD7ED558CCDULL;
		k ^= k >> 33;
		return k;
	}

	static size_t table_for(size_t count) {
		size_t cap = 64;
		while (cap < count * 2) {
			cap <<= 1;
		}
		return cap;
	}

	void grow() {
		std::vector<uint64_t> old;
		old.swap(table);
		table.assign(old.empty() ? 64 : old.size() * 2, 0);
		const size_t mask = table.size() - 1;
		for (uint64_t key : old) {
			if (key == 0) {
				continue;
			}
			size_t i = (size_t)(spread(key) & mask);
			while (table[i] != 0) {
				i = (i + 1) & mask;
			}
			table[i] = key;
		}
	}
};

} // namespace BlastBullets2D
