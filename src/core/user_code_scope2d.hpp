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
// Process-global (a handler of one factory may free a spawner firing into
// another), main thread only (the plugin never runs on another thread).
//
// The depth is a plain global defined in user_code_scope2d.cpp: a function
// local static of an inline function would be a GNU unique symbol, which pins
// the library (AGENTS.md §14, Orphan StringName leaks).
extern int user_code_depth_value2d;

inline int user_code_depth2d() {
	return user_code_depth_value2d;
}

class UserCodeScope2D {
public:
	UserCodeScope2D() { ++user_code_depth_value2d; }
	~UserCodeScope2D() { --user_code_depth_value2d; }
	UserCodeScope2D(const UserCodeScope2D &) = delete;
	UserCodeScope2D &operator=(const UserCodeScope2D &) = delete;
};

// Runs `fn` (user code the caller does not need to outlive) inside the scope.
template <typename F>
inline void run_user_code2d(F &&fn) {
	UserCodeScope2D scope;
	fn();
}

// After user code: `self` was deleted, or freed inside the scope (refused and
// queued), or queue_freed. Either way the running operation stops touching
// it, exactly where a deletion used to stop it. The ObjectDB lookup comes
// first: a deleted `self` is never dereferenced.
inline bool user_code_freed2d(const godot::Node *self, uint64_t self_id) {
	return godot::ObjectDB::get_instance(godot::ObjectID(self_id)) != static_cast<const godot::Object *>(self) || self->is_queued_for_deletion();
}

} // namespace BlastBullets2D
