#include "core/main_thread2d.hpp"

#include "core/warn_once2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace BlastBullets2D {

std::thread::id main_thread_id2d;

// Who puts the node into a sub thread: itself, an ancestor or nobody.
static const Node *sub_thread_owner(const Node &node) {
	const Node *at = &node;
	while (at != nullptr && at->get_process_thread_group() == Node::PROCESS_THREAD_GROUP_INHERIT) {
		at = at->get_parent();
	}
	return at != nullptr && at->get_process_thread_group() == Node::PROCESS_THREAD_GROUP_SUB_THREAD ? at : nullptr;
}

void settle_thread_group2d(Node &node) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return; // the scene keeps what was set: a configuration warning says it
	}
	const Node *owner = sub_thread_owner(node);
	if (owner == nullptr) {
		return;
	}
	// Once per class and level: a crowd of enemies says it in one line.
	const Node *level = owner == &node && node.get_parent() != nullptr ? node.get_parent() : owner;
	const String cls = node.get_class();
	const String name = node.get_name();
	const String above = owner == &node ? String("its") : String(owner->get_name()) + String("'s");
	const bool first = WarnOnce2D::first(level->get_instance_id(), 50, (int64_t)cls.hash());
	node.set_process_thread_group(Node::PROCESS_THREAD_GROUP_MAIN_THREAD);
	if ((int64_t)node.get_process_thread_messages() == 0) {
		// A group where nobody ticks drops its call_deferred_thread_group messages
		// without a word; in the level's group they arrived with the others' ticks.
		node.set_process_thread_messages(Node::FLAG_PROCESS_THREAD_MESSAGES_ALL);
	}
	if (first) {
		UtilityFunctions::push_warning(cls + String(" '") + name + String("' runs on the main thread only, ") + above + String(" process_thread_group is Sub Thread: it now has the group Main Thread of its own."));
	}
}

static void settle_queued(uint64_t id) {
	Node *node = Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(id)));
	if (node != nullptr && node->is_inside_tree()) {
		settle_thread_group2d(*node);
	}
}

void leave_sub_thread2d(const Node &node) {
	callable_mp_static(&settle_queued).call_deferred((uint64_t)node.get_instance_id());
}

void warn_of_sub_thread2d(const Node &node, PackedStringArray &r_warnings) {
	const Node *owner = sub_thread_owner(node);
	if (owner != nullptr) {
		r_warnings.push_back(String(node.get_class()) + String(" runs on the main thread only, ") + (owner == &node ? String("its") : String(owner->get_name()) + String("'s")) + String(" process_thread_group is Sub Thread: in the game it takes the group Main Thread of its own."));
	}
}

} // namespace BlastBullets2D
