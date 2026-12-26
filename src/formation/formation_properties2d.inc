// BulletFormation2D's inspector, one row per property in inspector order. The
// table expands into the declarations, the validated accessors (the error is
// "BulletFormation2D: <name> <text>, keeping the old value.") and the binds
// (bullet_formation2d.*). Every row's field is FormationSettings2D's of the
// same name.
//
// FORMATION_GROUP(title)
// FORMATION_ENUM(name, Enum, last_id, hint, gates)   gates: other properties
// FORMATION_BOOL(name, gates)                        show or hide with it
// FORMATION_REAL(name, hint, ok, text)               `v` is the new value
// FORMATION_INT(name, hint, ok, text)
// FORMATION_OWN(property_info, name)                 hand-written accessors

FORMATION_GROUP("Slots")
FORMATION_ENUM(layout, Layout, LAYOUT_CUSTOM, "Ring:0,Line:1,Wings:2,Grid:3,Trail:4,Custom:5", true)
FORMATION_INT(slot_count, "1,64,1,or_greater", v >= 1 && v <= pattern_max_bullets(), "must be between 1 and BulletPatterns2D.max_bullets_per_pattern")
FORMATION_REAL(radius, "0,500,0.5,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0")
FORMATION_REAL(arc_degrees, "0,360,0.5,degrees", v >= 0.0 && v <= 360.0, "must be between 0 and 360")
FORMATION_INT(ring_count, "1,8,1,or_greater", v >= 1, "must be at least 1")
FORMATION_REAL(ring_spacing, "0,200,0.5,or_greater,or_less,suffix:px", true, "must be a finite number")
FORMATION_REAL(spacing, "1,200,0.5,or_greater,suffix:px", v > 0.0, "must be a finite number > 0")
FORMATION_INT(columns, "1,32,1,or_greater", v >= 1, "must be at least 1")
FORMATION_REAL(wing_angle_degrees, "0,180,0.5,degrees", v >= 0.0 && v <= 180.0, "must be between 0 and 180")
FORMATION_OWN(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "custom_slots"), custom_slots)
FORMATION_OWN(PropertyInfo(Variant::VECTOR2, "slots_offset", PROPERTY_HINT_NONE, "suffix:px"), slots_offset)
FORMATION_BOOL(close_ranks, false)
FORMATION_ENUM(slot_choice, SlotChoice, SLOT_NEAREST, "First Free:0,Nearest:1", false)
FORMATION_ENUM(when_full, WhenFull, FULL_LAUNCH_OLDEST, "Fly On:0,Launch Oldest:1", false)

FORMATION_GROUP("Motion")
FORMATION_REAL(orbit_speed_degrees, "-720,720,1,or_greater,or_less,suffix:deg/s", true, "must be a finite number")
FORMATION_BOOL(alternate_rings, false)
FORMATION_BOOL(follow_rotation, false)
FORMATION_REAL(follow_smoothing_sec, "0,2,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
FORMATION_REAL(pulse_amount, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
FORMATION_REAL(pulse_period_sec, "0.05,10,0.05,or_greater,suffix:s", v > 0.0, "must be a finite number > 0")

FORMATION_GROUP("Joining")
FORMATION_REAL(travel_speed, "1,3000,1,or_greater,suffix:px/s", v > 0.0, "must be a finite number > 0")
FORMATION_REAL(swing_in_sec, "0,2,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
FORMATION_BOOL(hold_life_time, false)
FORMATION_ENUM(facing, Facing, FACE_KEEP, "Outward:0,Inward:1,Travel:2,Forward:3,Keep:4", false)
FORMATION_REAL(facing_turn_speed_degrees, "0,3600,1,or_greater,suffix:deg/s", v >= 0.0, "must be a finite number >= 0 (0 = at once)")

FORMATION_GROUP("Launching")
FORMATION_ENUM(launch_aim, LaunchAim, LAUNCH_KEEP, "Outward:0,Forward:1,Travel:2,Target:3,Keep:4", true)
FORMATION_OWN(PropertyInfo(Variant::STRING_NAME, "launch_target_group"), launch_target_group)
FORMATION_ENUM(launch_order, LaunchOrder, ORDER_NEAREST, "Slot:0,Oldest:1,Nearest:2", false)
FORMATION_REAL(launch_speed, "0,3000,1,or_greater,suffix:px/s", v >= 0.0, "must be a finite number >= 0 (0 = the bullet's own)")
FORMATION_REAL(launch_interval_sec, "0,2,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0 (0 = all at once)")
FORMATION_REAL(launch_min_hold_sec, "0,10,0.05,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
FORMATION_REAL(launched_life_time_sec, "0,20,0.05,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0 (0 = the bullet's own)")
FORMATION_ENUM(auto_launch, AutoLaunch, AUTO_LAUNCH_WHEN_FULL, "Off:0,Interval:1,When Full:2", true)
FORMATION_REAL(auto_launch_interval_sec, "0,10,0.05,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
FORMATION_INT(auto_launch_count, "0,64,1,or_greater", v >= 0, "must be at least 0 (0 = every bullet)")

FORMATION_GROUP("Returning")
FORMATION_REAL(return_after_sec, "0,10,0.05,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0 (0 = never)")
FORMATION_REAL(return_after_distance, "0,2000,1,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0 (0 = never)")
FORMATION_BOOL(return_on_hit, false)
FORMATION_INT(max_returns, "0,100,1,or_greater", v >= 0, "must be at least 0 (0 = no limit)")
FORMATION_BOOL(reserve_slots, false)

#undef FORMATION_GROUP
#undef FORMATION_ENUM
#undef FORMATION_BOOL
#undef FORMATION_REAL
#undef FORMATION_INT
#undef FORMATION_OWN
