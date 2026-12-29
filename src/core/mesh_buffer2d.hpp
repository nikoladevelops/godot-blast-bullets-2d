#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace BlastBullets2D {

// A growing list for values that are written a few at a time, thousands of
// times a frame (the corners of a mesh): it hands out room to write into. A
// std::vector clears that room first or copies a finished block into it through
// a library call, which took longer than working the values out.
template <typename T>
class MeshBuffer2D {
public:
	// Room for `count` more values, for the caller to fill. Good until the next
	// one is asked for.
	T *add(size_t count) {
		if (used + count > room.size()) {
			room.resize(std::max(used + count, room.size() * 2));
		}
		T *at = room.data() + used;
		used += count;
		return at;
	}
	void push_back(const T value) { *add(1) = value; }
	void add_same(size_t count, const T value) { std::fill_n(add(count), count, value); }
	void add_all(std::initializer_list<T> values) { std::copy(values.begin(), values.end(), add(values.size())); }
	void add_all(const MeshBuffer2D &other) {
		const size_t count = other.used;
		T *to = add(count); // `other` may be this one
		std::copy_n(other.room.data(), count, to);
	}

	// Keeps the room.
	void clear() { used = 0; }
	size_t size() const { return used; }
	bool empty() const { return used == 0; }
	const T *data() const { return room.data(); }
	T &operator[](size_t index) { return room[index]; }
	const T &operator[](size_t index) const { return room[index]; }
	const T *begin() const { return room.data(); }
	const T *end() const { return room.data() + used; }

private:
	std::vector<T> room;
	size_t used = 0;
};

// What is in it as one of Godot's packed arrays.
template <typename Packed, typename T>
Packed packed_copy(const MeshBuffer2D<T> &from) {
	Packed out;
	out.resize((int64_t)from.size());
	if (!from.empty()) {
		std::memcpy(out.ptrw(), from.data(), from.size() * sizeof(T));
	}
	return out;
}

} // namespace BlastBullets2D
