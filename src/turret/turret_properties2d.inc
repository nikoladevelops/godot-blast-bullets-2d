// BulletTurret2D's inspector, one row per property in inspector order (rows:
// core/property_table_declarations2d.inc). Every row's field is
// TurretSettings2D's of the same name.

ROW_GROUP("Turret")
ROW_BOOL(enabled, true)

ROW_GROUP("Targets")
ROW_ENUM(target_source, TargetSource, SOURCE_MOUSE, "Node Group:0,Node Path:1,Mouse:2", true)
ROW_OWN(PropertyInfo(Variant::STRING_NAME, "target_group"), target_group)
ROW_OWN(PropertyInfo(Variant::STRING_NAME, "filter_group"), filter_group)
ROW_OWN(PropertyInfo(Variant::NODE_PATH, "target_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node2D"), target_path)
ROW_ENUM(pick, Pick, PICK_RANDOM, "Nearest:0,Farthest:1,Least Turn:2,Highest Value:3,Lowest Value:4,Random:5", true)
ROW_OWN(PropertyInfo(Variant::STRING, "pick_property"), pick_property)
ROW_BOOL(keep_target, false)
ROW_REAL(max_range, "0,3000,1,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0 (0 = no limit)")
ROW_REAL(min_range, "0,1000,1,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0")
ROW_OWN(PropertyInfo(Variant::INT, "wall_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), wall_mask)
ROW_REAL(search_interval_sec, "0,2,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0 (0 = every frame)")

ROW_GROUP("Turning")
ROW_REAL(turn_speed_degrees, "0,1440,1,or_greater,suffix:deg/s", v >= 0.0, "must be a finite number >= 0 (0 = at once)")
ROW_REAL(arc_degrees, "0,360,1,suffix:deg", v >= 0.0 && v <= 360.0, "must be between 0 and 360 (360 = all around)")
ROW_BOOL(lead_target, true)
ROW_REAL(lead_speed, "0,3000,1,or_greater,suffix:px/s", v >= 0.0, "must be a finite number >= 0 (0 = as fast as the first gun shoots)")
ROW_BOOL(return_to_rest, false)

ROW_GROUP("Guns")
ROW_BOOL(guns_need_target, true)
ROW_REAL(fire_angle_degrees, "0,180,0.5,suffix:deg", v >= 0.0 && v <= 180.0, "must be between 0 and 180")
