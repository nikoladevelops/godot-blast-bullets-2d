#pragma once

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/object.hpp>

namespace BlastBullets2D {

// THE runtime model's first rule: every place the plugin hands control to
// user code (a signal emit, an attachment or timer callback, a script getter,
// a scene instantiation, a Resource whose last Ref drops, a node added to the
// tree) runs inside a UserCodeScope2D. While the depth is above zero:
// - a free() of any plugin object is refused in its PREDELETE and finished
//   with queue_free() at the end of the frame (R2);
// - structural factory calls are refused with one error (R3).
// Not per factory (a handler of one may free a spawner firing into another),
// but per thread: scenes load on worker threads, and what a setter runs there
// says nothing about the main thread (one shared count also loses steps when
// two threads count at once, and then never gets back to zero).
//
// The depth lives in user_code_scope2d.cpp: a static in an inline function
// would be a GNU unique symbol, which pins the library (AGENTS.md §14, Orphan
// StringName leaks), and an extern thread_local goes through a wrapper.
int &user_code_depth_of_thread2d();

inline int user_code_depth2d() {
	return user_code_depth_of_thread2d();
}

class UserCodeScope2D {
public:
	UserCodeScope2D() { ++user_code_depth_of_thread2d(); }
	~UserCodeScope2D() { --user_code_depth_of_thread2d(); }
	UserCodeScope2D(const UserCodeScope2D &) = delete;
	UserCodeScope2D &operator=(const UserCodeScope2D &) = delete;
};

// Runs `fn` (user code the caller does not need to outlive) inside the scope.
template <typename F>
inline void run_user_code2d(F &&fn) {
	UserCodeScope2D scope;
	fn();
}

// The object `self_id` was read from still exists. Godot never resolves an
// id again once its object is freed (the id carries a validator, also when a
// new object reuses the slot: probed over 2000 free/alloc rounds), so for an
// id taken from a live object this answers ObjectDB::get_instance(id) == it
// without godot-cpp's instance binding lookup (an engine mutex per call: about
// 130 instructions plus the lock, per volley several times per tick).
inline bool object_id_alive2d(uint64_t self_id) {
	return ::godot::gdextension_interface::object_get_instance_from_id(self_id) != nullptr;
}

// After user code: `self` was deleted, or freed inside the scope (refused and
// queued), or queue_freed. Either way the running operation stops touching
// it, exactly where a deletion used to stop it. The id lookup comes first: a
// deleted `self` is never dereferenced. `self_id` must be `self`'s own id,
// read while it was alive (every caller passes its captured self id).
inline bool user_code_freed2d(const godot::Node *self, uint64_t self_id) {
	return !object_id_alive2d(self_id) || self->is_queued_for_deletion();
}

} // namespace BlastBullets2D
