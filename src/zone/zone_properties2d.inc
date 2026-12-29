// BulletZone2D's inspector, one row per property in inspector order (rows:
// core/property_table_declarations2d.inc). Every row's field is
// ZoneSettings2D's of the same name.

ROW_GROUP("Zone")
ROW_BOOL(enabled, false)
ROW_ENUM(shape, Shape, SHAPE_RECTANGLE, "Circle:0,Rectangle:1", true)
ROW_REAL(radius, "0,1000,0.5,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(inner_radius, "0,1000,0.5,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0 (above 0 the circle is a ring)")
ROW_REAL(arc_degrees, "0,360,0.5,degrees", v >= 0.0 && v <= 360.0, "must be between 0 and 360 (360 = all around)")
ROW_OWN(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_NONE, "suffix:px"), size)
ROW_OWN(PropertyInfo(Variant::INT, "can_hit_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), can_hit_mask)
ROW_BOOL(count_bullet_size, false)

ROW_GROUP("Response")
ROW_ENUM(response, Response, RESPONSE_LET_THROUGH, "Clear:0,Reflect:1,Pickups:2,Let Through:3", true)
ROW_ENUM(reflect_mode, ReflectMode, REFLECT_AT_SHOOTER, "Mirror:0,Back:1,Outward:2,At Shooter:3", false)
ROW_REAL(reflect_speed_scale, "0,5,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_OWN(PropertyInfo(Variant::OBJECT, "reflected_data", PROPERTY_HINT_RESOURCE_TYPE, "BulletVolleyData2D"), reflected_data)
ROW_OWN(PropertyInfo(Variant::OBJECT, "pickup", PROPERTY_HINT_RESOURCE_TYPE, "BulletPickupData2D"), pickup)
ROW_OWN(PropertyInfo(Variant::NODE_PATH, "collector_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node2D"), collector_path)
ROW_OWN(PropertyInfo(Variant::OBJECT, "bullet_status", PROPERTY_HINT_RESOURCE_TYPE, "BulletStatus2D"), bullet_status)
ROW_BOOL(ends_lasers, false)
ROW_INT(capacity, "0,1000,1,or_greater", v >= 0, "must be at least 0 (0 = endless)")

ROW_GROUP("Field")
ROW_REAL(speed_scale, "0,2,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(pull, String::utf8("-2000,2000,1,or_greater,or_less,suffix:px/s²"), true, "must be a finite number")
ROW_REAL(swirl, String::utf8("-2000,2000,1,or_greater,or_less,suffix:px/s²"), true, "must be a finite number")
ROW_OWN(PropertyInfo(Variant::VECTOR2, "wind", PROPERTY_HINT_NONE, String::utf8("suffix:px/s²")), wind)
