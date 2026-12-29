#pragma once

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/string.hpp>

namespace BlastBullets2D {

// Its name; an instance Godot had to name itself ("@Area2D@41") goes by its
// scene's file.
inline godot::String node_name_in_words2d(const godot::Node &node) {
	const godot::String name = node.get_name();
	const godot::String file = node.get_scene_file_path();
	return name.begins_with("@") && !file.is_empty() ? file.get_file().get_basename() : name;
}

// A node the way a developer knows it: a scene by its name ("Goblin"), a part
// of one with it ("Goblin/Hurtbox"). In the level itself the parent says more
// than the level: "Walls/Left". Runs no user code.
inline godot::String node_in_words2d(const godot::Node &node) {
	const godot::Node *around = node.get_scene_file_path().is_empty() ? node.get_owner() : nullptr;
	if (around != nullptr && node.is_inside_tree() && around == node.get_tree()->get_current_scene()) {
		around = node.get_parent() != around ? node.get_parent() : nullptr;
	}
	const godot::String name = node_name_in_words2d(node);
	return around != nullptr ? node_name_in_words2d(*around) + "/" + name : name;
}

} // namespace BlastBullets2D
