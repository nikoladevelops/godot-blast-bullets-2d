#pragma once

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <thread>

namespace BlastBullets2D {
using namespace godot;

// The plugin runs on the main thread only (docs 12.3). Godot can take a node
// off it with one checkbox: process_thread_group = Sub Thread, on the node or
// on any ancestor. A tick there talks to servers that wait for the main thread,
// which waits for the tick: the game stands still for ever. So every plugin
// node takes the group Main Thread for itself (and what stands below it).

extern std::thread::id main_thread_id2d; // set when the library loads

inline bool on_main_thread2d() {
	return std::this_thread::get_id() == main_thread_id2d;
}

// Entering the tree: the group the node would tick in is known.
void settle_thread_group2d(Node &node);

// Godot tells nobody when a group is switched at runtime: the first tick on the
// wrong thread asks for the move and is left out. Safe from any thread.
void leave_sub_thread2d(const Node &node);

// First line of every plugin node's _notification: whether to go on with it.
inline bool stay_on_main_thread2d(Node &node, int what) {
	switch (what) {
		case Node::NOTIFICATION_PROCESS:
		case Node::NOTIFICATION_PHYSICS_PROCESS:
		case Node::NOTIFICATION_INTERNAL_PROCESS:
			if (!on_main_thread2d()) {
				leave_sub_thread2d(node);
				return false;
			}
			break;
		case Node::NOTIFICATION_ENTER_TREE:
			settle_thread_group2d(node);
			break;
	}
	return true;
}

// The same as a line for _get_configuration_warnings.
void warn_of_sub_thread2d(const Node &node, PackedStringArray &r_warnings);

} // namespace BlastBullets2D
