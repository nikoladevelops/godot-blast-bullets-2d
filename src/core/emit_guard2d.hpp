#pragma once

#include "core/user_code_scope2d.hpp"

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace BlastBullets2D {

// Godot refuses free() on an object that is emitting a signal ONLY in debug
// builds (Object::callp's lock check is DEBUG_ENABLED): in an exported
// release game a handler that frees the emitter deletes it while the plugin's
// code still runs on it. Every plugin node that emits (spawner, factory,
// volley) keeps one of these: its PREDELETE refuses a free while depth > 0
// (cancel_free(), refused_free = true) and the outermost emit then finishes
// it with queue_free(). Debug builds never get there (the engine refuses
// first, with its own error).
struct EmitGuardState2D {
	int depth = 0;
	bool refused_free = false;
};

// Runs user code `fn` under the guard of `node`: a free of `node` inside it
// is refused (its PREDELETE sees depth > 0) and finished with queue_free()
// when the outermost guarded call returns. Emits use it (emit_guarded2d);
// so does user code the plugin runs outside a signal where `node` must
// outlive the call (a script _get read inside the physics server's query
// flush: freeing the volley there would delete its area mid-iteration).
template <typename F>
void guarded_user_call2d(godot::Node *node, EmitGuardState2D &state, F &&fn) {
	const uint64_t id = (uint64_t)node->get_instance_id();
	++state.depth;
	run_user_code2d(fn);
	if (godot::ObjectDB::get_instance(godot::ObjectID(id)) != static_cast<godot::Object *>(node)) {
		return; // deleted anyway (cannot happen while the guard refuses): touch nothing
	}
	if (--state.depth == 0 && state.refused_free) {
		state.refused_free = false;
		node->queue_free();
	}
}

// The scope form of guarded_user_call2d, for a whole method: a bound setter
// that replaces a Resource drops the old Ref, and a script resource's
// PREDELETE may free `node` right there (godot-cpp's Ref::unref even writes
// the member after the delete). Inside the scope that free is refused and
// finished with queue_free() when the outermost scope ends, so the rest of
// the method runs on a live node.
class GuardedScope2D {
	godot::Node *node;
	EmitGuardState2D &state;
	uint64_t id;
	UserCodeScope2D scope; // closed after the destructor body, whatever it returns

public:
	GuardedScope2D(godot::Node *p_node, EmitGuardState2D &p_state) :
			node(p_node), state(p_state), id((uint64_t)p_node->get_instance_id()) {
		++state.depth;
	}
	~GuardedScope2D() {
		if (godot::ObjectDB::get_instance(godot::ObjectID(id)) != static_cast<godot::Object *>(node)) {
			return; // deleted anyway (cannot happen while the guard refuses): touch nothing
		}
		if (--state.depth == 0 && state.refused_free) {
			state.refused_free = false;
			node->queue_free();
		}
	}
	GuardedScope2D(const GuardedScope2D &) = delete;
	GuardedScope2D &operator=(const GuardedScope2D &) = delete;
};

// Emits through the guard of `emitter`.
template <typename... Args>
void emit_guarded2d(godot::Node *emitter, EmitGuardState2D &state, const godot::StringName &signal, const Args &...args) {
	guarded_user_call2d(emitter, state, [&]() { emitter->emit_signal(signal, args...); });
}

// The PREDELETE of a plugin node that holds nothing but its own state: true
// when this free() is refused (and finished with queue_free()), because a
// handler of its own signal or any other user code the plugin runs asked for
// it (runtime model R2), or because its destructor already runs.
inline bool refuse_free_in_user_code2d(godot::Node *node, EmitGuardState2D &state, bool destroying) {
	if (!destroying && state.depth == 0 && user_code_depth2d() == 0) {
		return false;
	}
	node->cancel_free();
	if (!destroying) {
		state.refused_free = state.refused_free || state.depth > 0;
		node->queue_free();
	}
	return true;
}

} // namespace BlastBullets2D
