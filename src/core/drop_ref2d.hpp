#pragma once

#include <godot_cpp/classes/ref.hpp>

namespace BlastBullets2D {

// Empties a Ref member, then drops the old object from a local. godot-cpp's
// Ref::unref() (and the move assignment) write the member AFTER deleting the
// object, and a script Resource's PREDELETE may free the member's owner right
// there: the write would land in freed memory. Here the member is already
// empty when the object dies. The caller must not touch the owner after this
// returns unless it re-checks it by id (ObjectDB).
template <typename T>
void drop_ref2d(godot::Ref<T> &member) {
	godot::Ref<T> dropped = member; // a copy: the member's unref below deletes nothing
	member.unref();
} // `dropped` dies here, writing only the local

} // namespace BlastBullets2D
