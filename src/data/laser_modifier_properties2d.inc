// LaserModifiers2D's inspector, one row per property in inspector order (rows:
// core/property_table_declarations2d.inc).

ROW_BOOL(enabled, false)

ROW_GROUP("Pattern")
ROW_REAL(beams_scale, "0.01,10,0.01,or_greater", (real_t)v > 0.0f, "must be finite and > 0")
ROW_INT(extra_beams, "-20,20,1,or_less,or_greater", v >= INT32_MIN, "must fit an int")
ROW_REAL(spread_scale, "0.01,10,0.01,or_greater", (real_t)v > 0.0f, "must be finite and > 0")
ROW_REAL(min_beam_angle_degrees, "0,360,0.1", v >= 0.0 && v <= 360.0, "must be between 0 and 360 (0 = off)")

ROW_GROUP("Shooting")
ROW_REAL(fire_rate_scale, "0.01,10,0.01,or_greater", (real_t)v > 0.0f, "must be finite and > 0")

ROW_GROUP("Beams")
ROW_REAL(width_scale, "0.01,10,0.01,or_greater", (real_t)v > 0.0f, "must be finite and > 0")
ROW_REAL(length_scale, "0.01,10,0.01,or_greater", (real_t)v > 0.0f, "must be finite and > 0")
ROW_REAL(speed_scale, "0.01,10,0.01,or_greater", (real_t)v > 0.0f, "must be finite and > 0")
ROW_REAL(charge_time_scale, "0,10,0.01,or_greater", v >= 0.0, "must be finite and >= 0")
ROW_REAL(active_time_scale, "0.01,10,0.01,or_greater", (real_t)v > 0.0f, "must be finite and > 0")
ROW_REAL(damage_scale, "0,10,0.01,or_greater", v >= 0.0, "must be finite and >= 0")
ROW_OWN(PropertyInfo(Variant::OBJECT, "custom_data", PROPERTY_HINT_RESOURCE_TYPE, "Resource"), custom_data)

ROW_GROUP("Hits and Walls")
ROW_REAL(hit_rate_scale, "0.01,10,0.01,or_greater", (real_t)v > 0.0f, "must be finite and > 0")
ROW_INT(extra_pierces, "-20,20,1,or_less,or_greater", v >= INT32_MIN, "must fit an int")
ROW_INT(extra_chain_jumps, "0,20,1,or_greater", v >= 0, "must be >= 0")
ROW_INT(extra_reflections, "0,16,1,or_greater", v >= 0, "must be >= 0")
ROW_OWN(PropertyInfo(Variant::INT, "reflect_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), reflect_mask)
