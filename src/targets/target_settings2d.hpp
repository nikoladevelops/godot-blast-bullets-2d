#pragma once
#include <godot_cpp/classes/physics_ray_query_parameters2d.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <vector>

namespace BlastBullets2D {
using namespace godot;
struct TargetSettings2D {
	int target_source = 0;
	StringName target_group;
	StringName filter_group;
	NodePath target_path;
	int pick = 0;
	String pick_property;
	bool keep_target = true;
	double max_range = 0.0;
	double min_range = 0.0;
	uint32_t wall_mask = 0;
	double search_interval_sec = 0.1;

	double turn_speed_degrees = 360.0;
	double arc_degrees = 360.0;
};
template <typename T>
using TargetList2D = std::vector<T>;
} //namespace BlastBullets2D
